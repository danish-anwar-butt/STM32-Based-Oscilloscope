#include "mainwindow.h"
#include "qcustomplot.h"

#include <QComboBox>
#include <QPushButton>
#include <QLabel>
#include <QDial>
#include <QGroupBox>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QWidget>
#include <QSerialPortInfo>
#include <QFont>
#include <QTimer>
#include <QWheelEvent>
#include <QFileDialog>
#include <QtMath>
#include <cmath>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    m_daq = new DaqController(this);

    auto *central = new QWidget(this);
    auto *rootLayout = new QHBoxLayout(central);   // scope on left, controls on right

    // --- Scope display (left, takes remaining space) ---
    m_scopeDisplay = new QCustomPlot();
    rootLayout->addWidget(m_scopeDisplay, 1);

    // --- Right-side control panel ---
    auto *controlPanel = new QWidget();
    controlPanel->setFixedWidth(260);
    auto *panelLayout = new QVBoxLayout(controlPanel);

    // Connection group
    m_portCombo = new QComboBox();
    auto *refreshBtn = new QPushButton("Refresh");
    m_connectBtn = new QPushButton("Connect");
    auto *connLayout = new QVBoxLayout();
    connLayout->addWidget(m_portCombo);
    connLayout->addWidget(refreshBtn);
    connLayout->addWidget(m_connectBtn);
    panelLayout->addWidget(makeGroup("CONNECTION", connLayout));

    // Mode + channel group (knobs side by side)
    m_modeDial = new QDial();
    m_modeDial->setRange(0, 1);
    m_modeDial->setNotchesVisible(true);
    m_modeDial->setFixedSize(60, 60);
    m_modeValueLabel = new QLabel("SINGLE");

    m_pinDial = new QDial();
    m_pinDial->setRange(0, 1);
    m_pinDial->setNotchesVisible(true);
    m_pinDial->setFixedSize(60, 60);
    m_pinValueLabel = new QLabel("A0");

    auto *modeRow = new QHBoxLayout();
    modeRow->addWidget(makeKnob("MODE", m_modeDial, m_modeValueLabel));
    modeRow->addWidget(makeKnob("CH SEL", m_pinDial, m_pinValueLabel));
    panelLayout->addWidget(makeGroup("CHANNEL", modeRow));

    // Rate group
    m_rateDial = new QDial();
    m_rateDial->setRange(5, 1000);
    m_rateDial->setSingleStep(m_rateStepKhz);
    m_rateDial->setPageStep(m_rateStepKhz);
    m_rateDial->setNotchesVisible(true);
    m_rateDial->setFixedSize(60, 60);
    m_rateDial->setValue(500);
    m_rateValueLabel = new QLabel("500 kHz");
    m_stepSizeBtn = new QPushButton("Step: 10 kHz");

    auto *rateLayout = new QVBoxLayout();
    rateLayout->addWidget(makeKnob("RATE (total)", m_rateDial, m_rateValueLabel), 0, Qt::AlignHCenter);
    rateLayout->addWidget(m_stepSizeBtn);
    panelLayout->addWidget(makeGroup("SAMPLE RATE", rateLayout));

    // Acquisition group
    m_startBtn       = new QPushButton("RUN");
    m_stopBtn        = new QPushButton("STOP");
    m_oneShotBtn     = new QPushButton("SINGLE SHOT");
    m_longCaptureBtn = new QPushButton("LONG CAPTURE: OFF");
    auto *acqLayout = new QVBoxLayout();
    acqLayout->addWidget(m_startBtn);
    acqLayout->addWidget(m_stopBtn);
    acqLayout->addWidget(m_oneShotBtn);
    acqLayout->addWidget(m_longCaptureBtn);
    panelLayout->addWidget(makeGroup("ACQUISITION", acqLayout));

    // Display group: domain toggle + zoom reset
    m_domainToggleBtn = new QPushButton("TIME DOMAIN");
    m_domainToggleBtn->setCheckable(true);
    m_resetZoomBtn = new QPushButton("RESET ZOOM");
    auto *displayLayout = new QVBoxLayout();
    displayLayout->addWidget(m_domainToggleBtn);
    displayLayout->addWidget(m_resetZoomBtn);
    panelLayout->addWidget(makeGroup("DISPLAY", displayLayout));

    panelLayout->addStretch();

    m_statusLabel = new QLabel("Not connected");
    m_statusLabel->setWordWrap(true);
    panelLayout->addWidget(m_statusLabel);

    rootLayout->addWidget(controlPanel);

    setCentralWidget(central);
    resize(1150, 700);
    setWindowTitle("STM32 Blue Pill DAQ - Scope");

    setupScopeDisplay();
    applyDarkTheme();
    refreshPortList();

    m_scopeDisplay->installEventFilter(this);

    connect(refreshBtn, &QPushButton::clicked, this, &MainWindow::refreshPortList);
    connect(m_connectBtn, &QPushButton::clicked, this, &MainWindow::onConnectClicked);
    connect(m_modeDial, &QDial::valueChanged, this, &MainWindow::onModeDialChanged);
    connect(m_pinDial, &QDial::valueChanged, this, &MainWindow::onPinDialChanged);
    connect(m_rateDial, &QDial::valueChanged, this, &MainWindow::onRateDialMoved);
    connect(m_rateDial, &QDial::sliderReleased, this, &MainWindow::onRateDialReleased);
    connect(m_stepSizeBtn, &QPushButton::clicked, this, &MainWindow::onToggleStepSize);
    connect(m_resetZoomBtn, &QPushButton::clicked, this, &MainWindow::onResetZoom);
    connect(m_longCaptureBtn, &QPushButton::clicked, this, &MainWindow::onLongCaptureClicked);
    connect(m_domainToggleBtn, &QPushButton::clicked, this, &MainWindow::onDomainToggled);
    connect(m_startBtn, &QPushButton::clicked, m_daq, &DaqController::startStreaming);
    connect(m_stopBtn, &QPushButton::clicked, m_daq, &DaqController::stopStreaming);
    connect(m_oneShotBtn, &QPushButton::clicked, m_daq, &DaqController::requestOneShot);

    connect(m_daq, &DaqController::singleBufferReady, this, &MainWindow::onSingleBuffer);
    connect(m_daq, &DaqController::dualBufferReady, this, &MainWindow::onDualBuffer);
    connect(m_daq, &DaqController::statusReceived, this, &MainWindow::onStatus);
    connect(m_daq, &DaqController::serialError, this, &MainWindow::onError);

    m_displayTimer = new QTimer(this);
    connect(m_displayTimer, &QTimer::timeout, this, &MainWindow::refreshDisplayFromLatest);
    m_displayTimer->start(50);
}

MainWindow::~MainWindow()
{
    if (m_fftPlan) fftw_destroy_plan(m_fftPlan);
    if (m_fftIn)   fftw_free(m_fftIn);
    if (m_fftOut)  fftw_free(m_fftOut);
}

QGroupBox *MainWindow::makeGroup(const QString &title, QLayout *innerLayout)
{
    auto *box = new QGroupBox(title);
    box->setLayout(innerLayout);
    return box;
}

QWidget *MainWindow::makeKnob(const QString &title, QDial *dial, QLabel *valueLabel)
{
    auto *container = new QWidget();
    auto *layout = new QVBoxLayout(container);
    layout->setAlignment(Qt::AlignCenter);

    auto *titleLabel = new QLabel(title);
    titleLabel->setAlignment(Qt::AlignCenter);
    titleLabel->setStyleSheet("color: #999999; font-size: 9px; font-weight: bold;");

    valueLabel->setAlignment(Qt::AlignCenter);
    valueLabel->setStyleSheet("color: #33ff33; font-size: 10px; font-weight: bold; font-family: monospace;");

    layout->addWidget(titleLabel);
    layout->addWidget(dial, 0, Qt::AlignCenter);
    layout->addWidget(valueLabel);

    return container;
}

void MainWindow::applyDarkTheme()
{
    setStyleSheet(
        "QMainWindow { background-color: #1a1a1a; }"
        "QWidget { background-color: #1a1a1a; color: #cccccc; }"
        "QLabel { color: #cccccc; }"
        "QGroupBox {"
        "  border: 1px solid #444444; border-radius: 4px; margin-top: 8px;"
        "  font-weight: bold; color: #999999;"
        "}"
        "QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 4px; }"
        "QComboBox {"
        "  background-color: #2a2a2a; color: #33ff33; border: 1px solid #444444;"
        "  padding: 3px; border-radius: 2px;"
        "}"
        "QPushButton {"
        "  background-color: #2a2a2a; color: #dddddd; border: 1px solid #555555;"
        "  border-radius: 4px; padding: 6px; font-weight: bold;"
        "}"
        "QPushButton:hover { background-color: #3a3a3a; }"
        "QPushButton:pressed { background-color: #444444; }"
        "QPushButton:checked { background-color: #2a5a2a; color: #33ff33; border: 1px solid #33ff33; }"
        "QDial { background-color: #2a2a2a; }"
        );
}

void MainWindow::setupScopeDisplay()
{
    m_scopeDisplay->addGraph();
    m_scopeDisplay->addGraph();

    QPen trace0Pen(QColor(51, 255, 51));
    trace0Pen.setWidth(2);
    QPen trace1Pen(QColor(255, 191, 0));
    trace1Pen.setWidth(2);
    m_scopeDisplay->graph(0)->setPen(trace0Pen);
    m_scopeDisplay->graph(1)->setPen(trace1Pen);

    m_scopeDisplay->setBackground(QBrush(QColor(0, 0, 0)));
    m_scopeDisplay->axisRect()->setBackground(QBrush(QColor(0, 0, 0)));

    QPen axisPen(QColor(100, 100, 100));
    m_scopeDisplay->xAxis->setBasePen(axisPen);
    m_scopeDisplay->yAxis->setBasePen(axisPen);
    m_scopeDisplay->xAxis->setTickPen(axisPen);
    m_scopeDisplay->yAxis->setTickPen(axisPen);
    m_scopeDisplay->xAxis->setSubTickPen(axisPen);
    m_scopeDisplay->yAxis->setSubTickPen(axisPen);
    m_scopeDisplay->xAxis->setTickLabelColor(QColor(150, 150, 150));
    m_scopeDisplay->yAxis->setTickLabelColor(QColor(150, 150, 150));
    m_scopeDisplay->xAxis->setLabelColor(QColor(150, 150, 150));
    m_scopeDisplay->yAxis->setLabelColor(QColor(150, 150, 150));

    m_scopeDisplay->xAxis->setLabel("Time (ms)");
    m_scopeDisplay->yAxis->setLabel("Voltage (V)");
    m_scopeDisplay->yAxis->setRange(0, AdcRefVoltage);

    QPen majorGridPen(QColor(40, 70, 40));
    QPen minorGridPen(QColor(25, 45, 25));
    minorGridPen.setStyle(Qt::DotLine);

    m_scopeDisplay->xAxis->grid()->setPen(majorGridPen);
    m_scopeDisplay->yAxis->grid()->setPen(majorGridPen);
    m_scopeDisplay->xAxis->grid()->setSubGridVisible(true);
    m_scopeDisplay->yAxis->grid()->setSubGridVisible(true);
    m_scopeDisplay->xAxis->grid()->setSubGridPen(minorGridPen);
    m_scopeDisplay->yAxis->grid()->setSubGridPen(minorGridPen);
    m_scopeDisplay->xAxis->setSubTicks(true);
    m_scopeDisplay->yAxis->setSubTicks(true);

    m_scopeDisplay->xAxis->setTickLabelFont(QFont("Monospace", 8));
    m_scopeDisplay->yAxis->setTickLabelFont(QFont("Monospace", 8));

    m_scopeDisplay->setInteractions(QCP::iRangeDrag);
}

void MainWindow::pushModeToFirmware()
{
    if (!m_daq->isOpen()) return;

    if (m_modeDial->value() == 1) {
        m_daq->setDualChannelMode();
    } else {
        quint8 pin = static_cast<quint8>(m_pinDial->value());
        m_daq->setSingleChannelMode(pin);
    }
}

void MainWindow::onModeDialChanged(int value)
{
    bool dual = (value == 1);
    m_modeValueLabel->setText(dual ? "DUAL" : "SINGLE");
    m_pinDial->setEnabled(!dual);
    pushModeToFirmware();
}

void MainWindow::onPinDialChanged(int value)
{
    m_pinValueLabel->setText(value == 1 ? "A1" : "A0");
    if (m_modeDial->value() == 0) {
        pushModeToFirmware();
    }
}

void MainWindow::onRateDialMoved(int value)
{
    int snapped = qRound(value / double(m_rateStepKhz)) * m_rateStepKhz;
    if (snapped != value) {
        m_rateDial->blockSignals(true);
        m_rateDial->setValue(snapped);
        m_rateDial->blockSignals(false);
    }
    m_rateValueLabel->setText(QString("%1 kHz").arg(snapped));
}

void MainWindow::onRateDialReleased()
{
    m_customRateHz = static_cast<quint32>(m_rateDial->value()) * 1000;
    m_daq->setSampleRateHz(m_customRateHz);
    m_statusLabel->setText(QString("Rate set to %1 Hz - press RUN/one-shot again").arg(m_customRateHz));
}

void MainWindow::onToggleStepSize()
{
    m_rateStepKhz = (m_rateStepKhz == 5) ? 10 : 5;
    m_rateDial->setSingleStep(m_rateStepKhz);
    m_rateDial->setPageStep(m_rateStepKhz);
    m_stepSizeBtn->setText(QString("Step: %1 kHz").arg(m_rateStepKhz));
    onRateDialMoved(m_rateDial->value());
}

void MainWindow::onResetZoom()
{
    bool freqMode = m_domainToggleBtn->isChecked();

    if (freqMode) {
        double nyquist = currentSampleRateHz() / 2.0;
        m_scopeDisplay->xAxis->setRange(0, nyquist);
        m_scopeDisplay->yAxis->setRange(-60, 80);
    } else {
        if (m_latestT.isEmpty()) {
            m_scopeDisplay->xAxis->setRange(0, 10);
        } else {
            m_scopeDisplay->xAxis->setRange(m_latestT.first(), m_latestT.last());
        }
        m_scopeDisplay->yAxis->setRange(0, AdcRefVoltage);
    }
    m_scopeDisplay->replot();
}

void MainWindow::onDomainToggled()
{
    bool freqMode = m_domainToggleBtn->isChecked();
    m_domainToggleBtn->setText(freqMode ? "FREQ DOMAIN" : "TIME DOMAIN");

    if (freqMode) {
        m_scopeDisplay->xAxis->setLabel("Frequency (Hz)");
        m_scopeDisplay->yAxis->setLabel("Magnitude (dB)");
        redrawFreqDomain();
    } else {
        m_scopeDisplay->xAxis->setLabel("Time (ms)");
        m_scopeDisplay->yAxis->setLabel("Voltage (V)");
        redrawTimeDomain();
    }
    onResetZoom();
}

void MainWindow::onLongCaptureClicked()
{
    if (!m_isLongCapturing) {
        QString path = QFileDialog::getSaveFileName(this, "Save capture as", QString(), "Binary (*.bin)");
        if (path.isEmpty()) return;

        if (m_daq->startLogging(path)) {
            m_daq->startStreaming();
            m_isLongCapturing = true;
            m_longCaptureBtn->setText("LONG CAPTURE: ON");
            m_statusLabel->setText("Logging to: " + path);
        }
    } else {
        m_daq->stopStreaming();
        m_daq->stopLogging();
        m_isLongCapturing = false;
        m_longCaptureBtn->setText("LONG CAPTURE: OFF");
    }
}

bool MainWindow::eventFilter(QObject *obj, QEvent *event)
{
    if (obj == m_scopeDisplay && event->type() == QEvent::Wheel) {
        handleScopeWheel(static_cast<QWheelEvent *>(event));
        return true;
    }
    return QMainWindow::eventFilter(obj, event);
}

void MainWindow::handleScopeWheel(QWheelEvent *event)
{
    double factor = (event->angleDelta().y() > 0) ? (1.0 / 1.2) : 1.2;
    QPointF pixelPos = event->position();   // Qt 5.15+; use event->pos() on older Qt

    double xCenter = m_scopeDisplay->xAxis->pixelToCoord(pixelPos.x());
    double yCenter = m_scopeDisplay->yAxis->pixelToCoord(pixelPos.y());

    bool zoomX = !(event->modifiers() & Qt::ControlModifier);
    bool zoomY = !(event->modifiers() & Qt::ShiftModifier);

    if (zoomX) {
        auto r = m_scopeDisplay->xAxis->range();
        m_scopeDisplay->xAxis->setRange(xCenter - (xCenter - r.lower) * factor,
                                        xCenter + (r.upper - xCenter) * factor);
    }
    if (zoomY) {
        auto r = m_scopeDisplay->yAxis->range();
        m_scopeDisplay->yAxis->setRange(yCenter - (yCenter - r.lower) * factor,
                                        yCenter + (r.upper - yCenter) * factor);
    }

    m_scopeDisplay->replot();
}

double MainWindow::currentSampleRateHz() const
{
    double totalRate = static_cast<double>(m_customRateHz);
    return (m_modeDial->value() == 1) ? (totalRate / 2.0) : totalRate;
}

QVector<double> MainWindow::makeTimeAxisMs(int numSamples) const
{
    double rateHz = currentSampleRateHz();
    double sampleIntervalMs = 1000.0 / rateHz;
    QVector<double> t(numSamples);
    for (int i = 0; i < numSamples; ++i) t[i] = i * sampleIntervalMs;
    return t;
}

QVector<double> MainWindow::rawToVoltage(const QVector<double> &raw) const
{
    QVector<double> volts(raw.size());
    for (int i = 0; i < raw.size(); ++i) volts[i] = (raw[i] / AdcMaxCount) * AdcRefVoltage;
    return volts;
}

void MainWindow::ensureFftPlan(int size)
{
    if (size == m_fftSize) return;

    if (m_fftPlan) fftw_destroy_plan(m_fftPlan);
    if (m_fftIn)   fftw_free(m_fftIn);
    if (m_fftOut)  fftw_free(m_fftOut);

    m_fftSize = size;
    m_fftIn   = (double *)fftw_malloc(sizeof(double) * size);
    m_fftOut  = (fftw_complex *)fftw_malloc(sizeof(fftw_complex) * (size / 2 + 1));
    m_fftPlan = fftw_plan_dft_r2c_1d(size, m_fftIn, m_fftOut, FFTW_ESTIMATE);
}

void MainWindow::computeFft(const QVector<double> &samples, double sampleRateHz,
                            QVector<double> &freqOut, QVector<double> &magDbOut)
{
    int n = samples.size();
    if (n < 8) { freqOut.clear(); magDbOut.clear(); return; }
    ensureFftPlan(n);

    // Hann window to reduce spectral leakage
    for (int i = 0; i < n; ++i) {
        double w = 0.5 - 0.5 * std::cos(2.0 * M_PI * i / (n - 1));
        m_fftIn[i] = samples[i] * w;
    }

    fftw_execute(m_fftPlan);

    int bins = n / 2 + 1;
    freqOut.resize(bins);
    magDbOut.resize(bins);

    for (int i = 0; i < bins; ++i) {
        double re = m_fftOut[i][0], im = m_fftOut[i][1];
        double mag = std::sqrt(re * re + im * im) / n;
        magDbOut[i] = 20.0 * std::log10(mag + 1e-12);
        freqOut[i] = i * sampleRateHz / n;
    }
}

void MainWindow::redrawTimeDomain()
{
    if (m_latestT.isEmpty()) return;

    m_scopeDisplay->graph(0)->setData(m_latestT, m_latestV0);
    if (m_latestIsDual) {
        m_scopeDisplay->graph(1)->setData(m_latestT, m_latestV1);
    } else {
        m_scopeDisplay->graph(1)->data()->clear();
    }
    m_scopeDisplay->replot();
}

void MainWindow::redrawFreqDomain()
{
    if (m_latestV0.isEmpty()) return;

    double rate = currentSampleRateHz();
    QVector<double> freq0, mag0;
    computeFft(m_latestV0, rate, freq0, mag0);
    m_scopeDisplay->graph(0)->setData(freq0, mag0);

    if (m_latestIsDual) {
        QVector<double> freq1, mag1;
        computeFft(m_latestV1, rate, freq1, mag1);
        m_scopeDisplay->graph(1)->setData(freq1, mag1);
    } else {
        m_scopeDisplay->graph(1)->data()->clear();
    }
    m_scopeDisplay->replot();
}

void MainWindow::refreshPortList()
{
    m_portCombo->clear();
    for (const auto &info : QSerialPortInfo::availablePorts())
        m_portCombo->addItem(info.portName());
}

void MainWindow::onConnectClicked()
{
    if (m_daq->isOpen()) {
        m_daq->close();
        m_connectBtn->setText("Connect");
        m_statusLabel->setText("Not connected");
    } else {
        QString port = m_portCombo->currentText();
        if (port.isEmpty()) { onError("No port selected"); return; }
        if (m_daq->open(port)) {
            m_connectBtn->setText("Disconnect");
            m_statusLabel->setText("Connected to " + port);
            pushModeToFirmware();
        }
    }
}

void MainWindow::onSingleBuffer(const QVector<double> &samples)
{
    m_latestT = makeTimeAxisMs(samples.size());
    m_latestV0 = rawToVoltage(samples);
    m_latestIsDual = false;
    m_haveNewData = true;
}

void MainWindow::onDualBuffer(const QVector<double> &ch0, const QVector<double> &ch1)
{
    m_latestT = makeTimeAxisMs(ch0.size());
    m_latestV0 = rawToVoltage(ch0);
    m_latestV1 = rawToVoltage(ch1);
    m_latestIsDual = true;
    m_haveNewData = true;
}

void MainWindow::refreshDisplayFromLatest()
{
    if (!m_haveNewData) return;
    m_haveNewData = false;

    if (m_domainToggleBtn->isChecked()) {
        redrawFreqDomain();
    } else {
        redrawTimeDomain();
    }
}

void MainWindow::onStatus(int state, quint32 overrun, int mode, int pin)
{
    m_statusLabel->setText(QString("State=%1 Overruns=%2 Mode=%3 Pin=%4")
                               .arg(state).arg(overrun).arg(mode).arg(pin));
}

void MainWindow::onError(const QString &msg)
{
    m_statusLabel->setText("Error: " + msg);
}
