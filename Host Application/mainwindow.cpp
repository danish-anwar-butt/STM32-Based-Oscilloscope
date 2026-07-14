#include "mainwindow.h"
#include "qcustomplot.h"

#include <QComboBox>
#include <QPushButton>
#include <QLabel>
#include <QDial>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QWidget>
#include <QSerialPortInfo>
#include <QFont>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    m_daq = new DaqController(this);

    auto *central = new QWidget(this);
    auto *mainLayout = new QVBoxLayout(central);

    // --- Scope display (main area) ---
    m_scopeDisplay = new QCustomPlot();
    mainLayout->addWidget(m_scopeDisplay, 1);

    // --- Control panel row ---
    auto *panelRow = new QHBoxLayout();

    // Port + connect group
    auto *connGroup = new QVBoxLayout();
    m_portCombo = new QComboBox();
    auto *refreshBtn = new QPushButton("Refresh");
    m_connectBtn = new QPushButton("Connect");
    connGroup->addWidget(new QLabel("PORT"));
    connGroup->addWidget(m_portCombo);
    connGroup->addWidget(refreshBtn);
    connGroup->addWidget(m_connectBtn);
    panelRow->addLayout(connGroup);

    // Mode knob
    m_modeDial = new QDial();
    m_modeDial->setRange(0, 1);
    m_modeDial->setNotchesVisible(true);
    m_modeDial->setWrapping(false);
    m_modeDial->setFixedSize(70, 70);
    m_modeValueLabel = new QLabel("SINGLE");
    panelRow->addWidget(makeKnob("MODE", m_modeDial, m_modeValueLabel));

    // Pin knob
    m_pinDial = new QDial();
    m_pinDial->setRange(0, 1);
    m_pinDial->setNotchesVisible(true);
    m_pinDial->setWrapping(false);
    m_pinDial->setFixedSize(70, 70);
    m_pinValueLabel = new QLabel("A0");
    panelRow->addWidget(makeKnob("CH SEL", m_pinDial, m_pinValueLabel));

    // Run controls
    auto *runGroup = new QVBoxLayout();
    m_startBtn   = new QPushButton("RUN");
    m_stopBtn    = new QPushButton("STOP");
    m_oneShotBtn = new QPushButton("SINGLE SHOT");
    runGroup->addWidget(new QLabel("ACQUISITION"));
    runGroup->addWidget(m_startBtn);
    runGroup->addWidget(m_stopBtn);
    runGroup->addWidget(m_oneShotBtn);
    panelRow->addLayout(runGroup);

    panelRow->addStretch();

    mainLayout->addLayout(panelRow);

    m_statusLabel = new QLabel("Not connected");
    mainLayout->addWidget(m_statusLabel);

    setCentralWidget(central);
    resize(1100, 700);
    setWindowTitle("STM32 Blue Pill DAQ - Scope");

    setupScopeDisplay();
    applyDarkTheme();
    refreshPortList();

    connect(refreshBtn, &QPushButton::clicked, this, &MainWindow::refreshPortList);
    connect(m_connectBtn, &QPushButton::clicked, this, &MainWindow::onConnectClicked);
    connect(m_modeDial, &QDial::valueChanged, this, &MainWindow::onModeDialChanged);
    connect(m_pinDial, &QDial::valueChanged, this, &MainWindow::onPinDialChanged);
    connect(m_startBtn, &QPushButton::clicked, m_daq, &DaqController::startStreaming);
    connect(m_stopBtn, &QPushButton::clicked, m_daq, &DaqController::stopStreaming);
    connect(m_oneShotBtn, &QPushButton::clicked, m_daq, &DaqController::requestOneShot);

    connect(m_daq, &DaqController::singleBufferReady, this, &MainWindow::onSingleBuffer);
    connect(m_daq, &DaqController::dualBufferReady, this, &MainWindow::onDualBuffer);
    connect(m_daq, &DaqController::statusReceived, this, &MainWindow::onStatus);
    connect(m_daq, &DaqController::serialError, this, &MainWindow::onError);
}

QWidget *MainWindow::makeKnob(const QString &title, QDial *dial, QLabel *valueLabel)
{
    auto *container = new QWidget();
    auto *layout = new QVBoxLayout(container);
    layout->setAlignment(Qt::AlignCenter);

    auto *titleLabel = new QLabel(title);
    titleLabel->setAlignment(Qt::AlignCenter);
    titleLabel->setStyleSheet("color: #999999; font-size: 10px; font-weight: bold;");

    valueLabel->setAlignment(Qt::AlignCenter);
    valueLabel->setStyleSheet("color: #33ff33; font-size: 11px; font-weight: bold; font-family: monospace;");

    layout->addWidget(titleLabel);
    layout->addWidget(dial, 0, Qt::AlignCenter);
    layout->addWidget(valueLabel);

    return container;
}

void MainWindow::applyDarkTheme()
{
    // Overall panel styling - dark instrument-panel look
    setStyleSheet(
        "QMainWindow { background-color: #1a1a1a; }"
        "QWidget { background-color: #1a1a1a; color: #cccccc; }"
        "QLabel { color: #cccccc; }"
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
        "QDial {"
        "  background-color: #2a2a2a;"
        "}"
        );
}

void MainWindow::setupScopeDisplay()
{
    m_scopeDisplay->addGraph();   // ch0
    m_scopeDisplay->addGraph();   // ch1

    // Classic scope phosphor colors: green primary trace, amber/yellow secondary
    QPen trace0Pen(QColor(51, 255, 51));    // phosphor green
    trace0Pen.setWidth(2);
    QPen trace1Pen(QColor(255, 191, 0));    // amber
    trace1Pen.setWidth(2);
    m_scopeDisplay->graph(0)->setPen(trace0Pen);
    m_scopeDisplay->graph(1)->setPen(trace1Pen);

    // Black CRT-style background
    m_scopeDisplay->setBackground(QBrush(QColor(0, 0, 0)));
    m_scopeDisplay->axisRect()->setBackground(QBrush(QColor(0, 0, 0)));

    // Axis styling: dim green, like a scope graticule label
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

    // Graticule: fine dim-green grid, like a real scope's 8x10 division screen
    QPen majorGridPen(QColor(40, 70, 40));
    majorGridPen.setStyle(Qt::SolidLine);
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
    // m_scopeDisplay->xAxis->ticker()->setSubTickCount(4);
    // m_scopeDisplay->yAxis->ticker()->setSubTickCount(4);

    // Zero-volt / center gridline slightly brighter, like scope center reticle
    m_scopeDisplay->xAxis->setTickLabelFont(QFont("Monospace", 8));
    m_scopeDisplay->yAxis->setTickLabelFont(QFont("Monospace", 8));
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
    if (m_modeDial->value() == 0) {   // only meaningful in single-channel mode
        pushModeToFirmware();
    }
}

double MainWindow::currentSampleRateHz() const
{
    return (m_modeDial->value() == 1) ? DualChannelRateHz : SingleChannelRateHz;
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
    QVector<double> t = makeTimeAxisMs(samples.size());
    QVector<double> v = rawToVoltage(samples);

    m_scopeDisplay->graph(0)->setData(t, v);
    m_scopeDisplay->graph(1)->data()->clear();
    m_scopeDisplay->xAxis->setRange(t.first(), t.last());
    m_scopeDisplay->replot();
}

void MainWindow::onDualBuffer(const QVector<double> &ch0, const QVector<double> &ch1)
{
    QVector<double> t  = makeTimeAxisMs(ch0.size());
    QVector<double> v0 = rawToVoltage(ch0);
    QVector<double> v1 = rawToVoltage(ch1);

    m_scopeDisplay->graph(0)->setData(t, v0);
    m_scopeDisplay->graph(1)->setData(t, v1);
    m_scopeDisplay->xAxis->setRange(t.first(), t.last());
    m_scopeDisplay->replot();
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
