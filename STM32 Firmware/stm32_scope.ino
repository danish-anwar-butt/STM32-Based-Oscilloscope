#include <HardwareTimer.h>
#include <STM32ADC.h>

USBSerial usb;

#define maxSamples      4096
#define halfSamples     (maxSamples / 2)
#define halfBytes       (halfSamples * sizeof(uint16_t))

uint16_t adcbuffer[maxSamples];
uint16_t *buffers[2];

volatile uint8_t bufr;
volatile uint8_t bufw;
volatile uint32_t overrunCount = 0;

enum StreamState { STOPPED, STREAMING, ONE_SHOT_PENDING };
volatile StreamState streamState = STOPPED;

enum AdcMode { MODE_SINGLE = 0, MODE_DUAL = 1 };
volatile AdcMode currentMode = MODE_SINGLE;
volatile uint8_t singleChannelPin = 0;   // 0 = A0, 1 = A1, etc.

uint8 pinsBuf[2] = {0, 1};   // scratch array passed to setPins()

STM32ADC myADC(ADC1);
volatile uint32_t userTriggerHz = 500000;   // total trigger rate; per-channel = this/2 in dual mode


void sendUSB(const uint8_t *data, uint32_t len) {
    if (!(usb.isConnected())) 
      return;
    uint32_t sent = 0;
    uint32_t chunk = 0;
    while (sent < len) {
        chunk = len - sent;
        if (chunk > 128) chunk = 128;   // safe CDC packet-size chunk
        uint32_t n = usb.write((uint8_t *)(data + sent), chunk);
        usb.flush();
        if (n == 0) {
            // TX buffer full / host not reading fast enough
            continue;   // or add a small delay/backoff here
        }
        sent += n;
    }
}

void DmaIRQ(void) {
  uint8_t next = (bufw + 1) % 2;
  if (next == bufr) overrunCount++;
  bufw = next;
}

// Reconfigures Timer3 period, ADC pin(s)/scan mode, and restarts the
// DMA+ADC chain for the currently selected mode. Always leaves
// streamState = STOPPED so the host must explicitly re-arm with 'G'/'O'
// after a mode change - avoids racing a reconfig against in-flight data.
void applyConfig() {
  Timer3.pause();
  streamState = STOPPED;
  bufr = 0;
  bufw = 0;

  uint32_t periodus;

  if (currentMode == MODE_DUAL) {
    pinsBuf[0] = 0;
    pinsBuf[1] = 1;
    pinMode(pinsBuf[0], INPUT_ANALOG);
    pinMode(pinsBuf[1], INPUT_ANALOG);
    myADC.setPins(pinsBuf, 2);
    myADC.setScanMode();
    periodus = 1000000UL / userTriggerHz;
  } 
  else {
    pinsBuf[0] = singleChannelPin;
    pinMode(pinsBuf[0], INPUT_ANALOG);
    myADC.setPins(pinsBuf, 1);
    periodus = 1000000UL / userTriggerHz;
  }

  Timer3.setPeriod(periodus);
  Timer3.setMasterModeTrGo(TIMER_CR2_MMS_UPDATE);
  Timer3.refresh();

  myADC.setDMA(adcbuffer, maxSamples,
               (DMA_MINC_MODE | DMA_CIRC_MODE | DMA_HALF_TRNS | DMA_TRNS_CMPLT),
               DmaIRQ);
  myADC.setTrigger(ADC_EXT_EV_TIM3_TRGO);
  myADC.startConversion();

  Timer3.resume();
}

// Blocking read of one more command byte with a short timeout, used only
// for the rare multi-byte control commands (mode/pin select) - not on
// the data path, so a few ms of blocking here doesn't affect throughput.
int readByteTimeout(uint32_t timeoutMs) {
  uint32_t t0 = millis();
  while (!usb.available()) {
    if (millis() - t0 > timeoutMs) return -1;
  }
  return usb.read();
}

void processHostCommands() {
  while (usb.available()) {
    int c = usb.read();
    switch (c) {
      case 'G': streamState = STREAMING; break;
      case 'S': streamState = STOPPED; break;
      case 'O': streamState = ONE_SHOT_PENDING; break;

      case 'M': {   // 'M' + mode byte ('0' = single, '1' = dual)
        int m = readByteTimeout(200);
        if (m == '0') { currentMode = MODE_SINGLE; applyConfig(); }
        else if (m == '1') { currentMode = MODE_DUAL; applyConfig(); }
        break;
      }

      case 'P': {   // 'P' + pin byte ('0' = A0, '1' = A1, ...), single-channel mode only
        int p = readByteTimeout(200);
        if (p >= '0' && p <= '9') {
          singleChannelPin = (uint8_t)(p - '0');
          if (currentMode == MODE_SINGLE) applyConfig();
        }
        break;
      }

      case '?': {
        char status[64];
        int len = snprintf(status, sizeof(status),
                            "STATE=%d OVR=%lu MODE=%d PIN=%d\r\n",
                            (int)streamState, (unsigned long)overrunCount,
                            (int)currentMode, (int)singleChannelPin);
        usb.write((uint8_t *)status, len);
        usb.flush();
        break;
      }
      case 'R': {   // 'R' + ASCII digits + '\r', e.g. "R300000\r" for 300 kHz total trigger
        char digits[8];
        int idx = 0;
        while (idx < 7) {
          int c2 = readByteTimeout(200);
          if (c2 < 0 || c2 == '\r') break;
          if (c2 >= '0' && c2 <= '9') digits[idx++] = (char)c2;
        }
        digits[idx] = '\0';
        uint32_t rate = (uint32_t)atol(digits);
        if (rate >= 1000 && rate <= 1000000) {   // sane clamp: 1 kHz - 1 MHz
          userTriggerHz = rate;
          applyConfig();
        }
        break;
      }
      default: break;   // ignore unrecognized bytes
    }
  }
}

void setup() {
  usb.begin();
  uint32_t t0 = millis();
  while (!usb.isConnected() && (millis() - t0) < 5000) {}

  buffers[0] = &adcbuffer[0];
  buffers[1] = &adcbuffer[halfSamples];

  myADC.calibrate();
  myADC.setSampleRate(ADC_SMPR_1_5);

  applyConfig();   // starts in MODE_SINGLE on pin A0 by default

}

void loop() {
  processHostCommands();

  if (bufr != bufw) {
    switch (streamState) {
      case STREAMING:
        sendUSB((uint8_t *)buffers[bufr],halfBytes);
        break;
      case ONE_SHOT_PENDING:
        sendUSB((uint8_t *)buffers[bufr],halfBytes);
        streamState = STOPPED;
        break;
      case STOPPED:
      default:
        break;
    }
    bufr = (bufr + 1) % 2;
  }
  delay(10);
}
