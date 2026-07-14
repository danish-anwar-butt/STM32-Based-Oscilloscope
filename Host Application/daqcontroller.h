#pragma once

#include <QObject>
#include <QSerialPort>
#include <QByteArray>
#include <QVector>

class DaqController : public QObject
{
    Q_OBJECT

public:
    enum Mode { SingleChannel = 0, DualChannel = 1 };

    // Must match firmware: halfSamples * sizeof(uint16_t)
    static constexpr int SamplesPerBuffer = 2048;   // total slots in one DMA half-buffer
    static constexpr int BytesPerBuffer   = SamplesPerBuffer * sizeof(quint16);

    explicit DaqController(QObject *parent = nullptr);
    ~DaqController();

    bool open(const QString &portName, qint32 baudRate = 115200);
    void close();
    bool isOpen() const;

public slots:
    void startStreaming();                 // 'G'
    void stopStreaming();                  // 'S'
    void requestOneShot();                 // 'O'
    void setSingleChannelMode(quint8 pin); // 'M''0' + 'P'<pin>
    void setDualChannelMode();             // 'M''1'
    void queryStatus();                    // '?' - only call while stopped

signals:
    void singleBufferReady(const QVector<double> &samples);
    void dualBufferReady(const QVector<double> &ch0, const QVector<double> &ch1);
    void statusReceived(int state, quint32 overrunCount, int mode, int pin);
    void serialError(const QString &message);
    void connectionStateChanged(bool connected);

private slots:
    void onReadyRead();
    void onSerialError(QSerialPort::SerialPortError error);

private:
    void sendRaw(const QByteArray &bytes);
    void tryExtractStatusLine();
    void tryExtractBinaryFrames();

    QSerialPort m_port;
    QByteArray  m_rxBuffer;
    Mode        m_mode = SingleChannel;
    bool        m_expectingStatusLine = false;
};
