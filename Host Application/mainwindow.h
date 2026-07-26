#pragma once

#include <QMainWindow>
#include <QVector>
#include <fftw3.h>
#include "daqcontroller.h"

class QComboBox;
class QPushButton;
class QLabel;
class QDial;
class QGroupBox;
class QCustomPlot;
class QWheelEvent;
class QTimer;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private slots:
    void onConnectClicked();
    void onModeDialChanged(int value);
    void onPinDialChanged(int value);
    void onSingleBuffer(const QVector<double> &samples);
    void onDualBuffer(const QVector<double> &ch0, const QVector<double> &ch1);
    void onStatus(int state, quint32 overrun, int mode, int pin);
    void onError(const QString &msg);

    void onRateDialMoved(int value);
    void onRateDialReleased();
    void onToggleStepSize();
    void onResetZoom();
    void onLongCaptureClicked();
    void onDomainToggled();
    void refreshDisplayFromLatest();

protected:
    bool eventFilter(QObject *obj, QEvent *event) override;

private:
    void refreshPortList();
    void setupScopeDisplay();
    void applyDarkTheme();
    QWidget *makeKnob(const QString &title, QDial *dial, QLabel *valueLabel);
    QGroupBox *makeGroup(const QString &title, QLayout *innerLayout);
    void pushModeToFirmware();
    void handleScopeWheel(QWheelEvent *event);
    void ensureFftPlan(int size);
    void computeFft(const QVector<double> &samples, double sampleRateHz,
                    QVector<double> &freqOut, QVector<double> &magDbOut);
    void redrawTimeDomain();
    void redrawFreqDomain();

    double currentSampleRateHz() const;
    QVector<double> makeTimeAxisMs(int numSamples) const;
    QVector<double> rawToVoltage(const QVector<double> &raw) const;

    DaqController *m_daq;

    QComboBox   *m_portCombo;
    QDial       *m_modeDial;
    QLabel      *m_modeValueLabel;
    QDial       *m_pinDial;
    QLabel      *m_pinValueLabel;
    QDial       *m_rateDial;
    QLabel      *m_rateValueLabel;
    QPushButton *m_stepSizeBtn;
    QPushButton *m_connectBtn;
    QPushButton *m_startBtn;
    QPushButton *m_stopBtn;
    QPushButton *m_oneShotBtn;
    QPushButton *m_resetZoomBtn;
    QPushButton *m_longCaptureBtn;
    QPushButton *m_domainToggleBtn;   // checkable: unchecked = time, checked = freq
    QLabel      *m_statusLabel;

    QCustomPlot *m_scopeDisplay;

    int      m_rateStepKhz = 10;
    quint32  m_customRateHz = 500000;

    bool m_isLongCapturing = false;

    QVector<double> m_latestT, m_latestV0, m_latestV1;
    bool m_latestIsDual = false;
    bool m_haveNewData = false;
    QTimer *m_displayTimer = nullptr;

    // FFTW plan, reused across buffers of the same fixed size
    int           m_fftSize = 0;
    double       *m_fftIn   = nullptr;
    fftw_complex *m_fftOut  = nullptr;
    fftw_plan     m_fftPlan = nullptr;

    static constexpr double AdcRefVoltage = 3.3;
    static constexpr double AdcMaxCount   = 4095.0;
};
