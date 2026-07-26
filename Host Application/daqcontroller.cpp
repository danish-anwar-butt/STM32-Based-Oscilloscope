#include "daqcontroller.h"
#include <cstring>

DaqController::DaqController(QObject *parent)
    : QObject(parent)
{
    connect(&m_port, &QSerialPort::readyRead, this, &DaqController::onReadyRead);
    connect(&m_port, &QSerialPort::errorOccurred, this, &DaqController::onSerialError);
}

DaqController::~DaqController()
{
    close();
}

bool DaqController::open(const QString &portName, qint32 baudRate)
{
    m_port.setPortName(portName);
    m_port.setBaudRate(baudRate);
    m_port.setDataBits(QSerialPort::Data8);
    m_port.setParity(QSerialPort::NoParity);
    m_port.setStopBits(QSerialPort::OneStop);
    m_port.setFlowControl(QSerialPort::NoFlowControl);

    if (!m_port.open(QIODevice::ReadWrite)) {
        emit serialError(m_port.errorString());
        return false;
    }

    // Many USB-CDC firmware stacks (including Arduino_STM32/libmaple) gate
    // data transmission on isConnected(), which reflects DTR, not just
    // enumeration. Terminal apps assert this automatically; QSerialPort
    // does not unless told to.
    m_port.setDataTerminalReady(true);
    m_port.setRequestToSend(true);

    m_rxBuffer.clear();
    m_expectingStatusLine = false;
    emit connectionStateChanged(true);
    return true;
}

void DaqController::close()
{
    if (m_port.isOpen()) {
        stopStreaming();
        stopLogging();
        m_port.waitForBytesWritten(100);
        m_port.setDataTerminalReady(false);
        m_port.close();
        emit connectionStateChanged(false);
    }
}

bool DaqController::isOpen() const
{
    return m_port.isOpen();
}

void DaqController::sendRaw(const QByteArray &bytes)
{
    if (!m_port.isOpen()) {
        emit serialError("Port not open");
        return;
    }
    m_port.write(bytes);
    m_port.flush();
}

void DaqController::startStreaming() { sendRaw("G"); }
void DaqController::stopStreaming()  { sendRaw("S"); }
void DaqController::requestOneShot() { sendRaw("O"); }

void DaqController::setSingleChannelMode(quint8 pin)
{
    m_mode = SingleChannel;
    sendRaw(QByteArray("M0"));
    QByteArray pinCmd = "P";
    pinCmd.append(char('0' + pin));
    sendRaw(pinCmd);
}

void DaqController::setDualChannelMode()
{
    m_mode = DualChannel;
    sendRaw(QByteArray("M1"));
}

void DaqController::setSampleRateHz(quint32 hz)
{
    QByteArray cmd = "R" + QByteArray::number(hz) + "\r";
    sendRaw(cmd);
}

void DaqController::queryStatus()
{
    // Only safe while stopped - status text can interleave with binary
    // frames if sent mid-stream, since there's no framing byte to tell
    // the parser "this chunk is text, not samples."
    m_expectingStatusLine = true;
    sendRaw("?");
}

bool DaqController::startLogging(const QString &filePath)
{
    stopLogging();

    m_logFile = new QFile(filePath, this);
    if (!m_logFile->open(QIODevice::WriteOnly)) {
        emit serialError("Failed to open log file: " + m_logFile->errorString());
        delete m_logFile;
        m_logFile = nullptr;
        return false;
    }
    return true;
}

void DaqController::stopLogging()
{
    if (m_logFile) {
        m_logFile->close();
        delete m_logFile;
        m_logFile = nullptr;
    }
}

void DaqController::onReadyRead()
{
    m_rxBuffer.append(m_port.readAll());

    if (m_expectingStatusLine) {
        tryExtractStatusLine();
    } else {
        tryExtractBinaryFrames();
    }
}

void DaqController::tryExtractStatusLine()
{
    int idx = m_rxBuffer.indexOf("\r\n");
    if (idx < 0) return;

    QByteArray line = m_rxBuffer.left(idx);
    m_rxBuffer.remove(0, idx + 2);
    m_expectingStatusLine = false;

    int state = -1, mode = -1, pin = -1;
    quint32 overruns = 0;
    for (const QByteArray &part : line.split(' ')) {
        if (part.startsWith("STATE=")) state = part.mid(6).toInt();
        else if (part.startsWith("OVR="))  overruns = part.mid(4).toUInt();
        else if (part.startsWith("MODE=")) mode = part.mid(5).toInt();
        else if (part.startsWith("PIN="))  pin = part.mid(4).toInt();
    }
    emit statusReceived(state, overruns, mode, pin);

    tryExtractBinaryFrames();
}

void DaqController::tryExtractBinaryFrames()
{
    while (m_rxBuffer.size() >= BytesPerBuffer) {
        const char *rawBytes = m_rxBuffer.constData();

        if (m_logFile) {
            m_logFile->write(rawBytes, BytesPerBuffer);
        }

        const quint16 *raw = reinterpret_cast<const quint16 *>(rawBytes);
        // STM32 and typical PC hosts are both little-endian; no byte-swap
        // needed here, but don't assume this if porting to a big-endian host.

        if (m_mode == DualChannel) {
            QVector<double> ch0(SamplesPerBuffer / 2), ch1(SamplesPerBuffer / 2);
            for (int i = 0, j = 0; i < SamplesPerBuffer; i += 2, ++j) {
                ch0[j] = raw[i];
                ch1[j] = raw[i + 1];
            }
            emit dualBufferReady(ch0, ch1);
        } else {
            QVector<double> samples(SamplesPerBuffer);
            for (int i = 0; i < SamplesPerBuffer; ++i) samples[i] = raw[i];
            emit singleBufferReady(samples);
        }

        m_rxBuffer.remove(0, BytesPerBuffer);
    }
}

void DaqController::onSerialError(QSerialPort::SerialPortError error)
{
    if (error == QSerialPort::NoError) return;
    emit serialError(m_port.errorString());
}
