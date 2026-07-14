#pragma once

#include <QMainWindow>
#include <QVector>
#include "daqcontroller.h"


class QComboBox;
class QPushButton;
class QLabel;
class QDial;
class QCustomPlot;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);

private slots:
    void onConnectClicked();
    void onModeDialChanged(int value);
    void onPinDialChanged(int value);
    void onSingleBuffer(const QVector<double> &samples);
    void onDualBuffer(const QVector<double> &ch0, const QVector<double> &ch1);
    void onStatus(int state, quint32 overrun, int mode, int pin);
    void onError(const QString &msg);

private:
    void refreshPortList();
    void setupScopeDisplay();
    void applyDarkTheme();
    QWidget *makeKnob(const QString &title, QDial *dial, QLabel *valueLabel);
    void pushModeToFirmware();

    double currentSampleRateHz() const;
    QVector<double> makeTimeAxisMs(int numSamples) const;
    QVector<double> rawToVoltage(const QVector<double> &raw) const;

    DaqController *m_daq;

    QComboBox   *m_portCombo;
    QDial       *m_modeDial;
    QLabel      *m_modeValueLabel;
    QDial       *m_pinDial;
    QLabel      *m_pinValueLabel;
    QPushButton *m_connectBtn;
    QPushButton *m_startBtn;
    QPushButton *m_stopBtn;
    QPushButton *m_oneShotBtn;
    QLabel      *m_statusLabel;

    QCustomPlot *m_scopeDisplay;

    static constexpr double SingleChannelRateHz = 500000.0;
    static constexpr double DualChannelRateHz   = 200000.0;
    static constexpr double AdcRefVoltage       = 3.3;
    static constexpr double AdcMaxCount         = 4095.0;
};
