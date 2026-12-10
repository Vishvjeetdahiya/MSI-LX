#include "mainwindow.h"
#include "./ui_mainwindow.h"
#include "operate.h"
#include "settings.h"
#include "statusdialog.h"
#include "titlebar.h"
#include <QActionGroup>
#include <QTimer>
#include <QColorDialog>
#include <QDBusConnection>
#include <QHoverEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPen>
#include <QSettings>
#include <QStyle>
#include <QWindow>
#include <bit>
#include "keyboard/keyboard_layout.h"
#include "keyboard/perkeystudiodialog.h"

Operate operate;
PowerMonitor powerMonitor;

bool isActive = false;
bool isUpdateDataError = false;

QTimer *realtimeUpdateTimer = new QTimer;

MainWindow::MainWindow(QWidget *parent)
        : QMainWindow(parent), ui(new Ui::MainWindow) {
    ui->setupUi(this);

    connect(ui->advancedFanControlCheckBox, &QCheckBox::toggled, this, &MainWindow::setFanModeAdvanced);

    fan1Curve = ui->fan1CurveWidget;
    fan2Curve = ui->fan2CurveWidget;

    connect(fan1Curve, &FanCurveWidget::curveChanged, this, &MainWindow::checkFanSettingsChanged);
    connect(fan2Curve, &FanCurveWidget::curveChanged, this, &MainWindow::checkFanSettingsChanged);

    connect(ui->fanSpeedResetButton, &QPushButton::clicked, this, &MainWindow::updateFanSpeedSettings);
    connect(ui->fanSpeedApplyButton, &QPushButton::clicked, this, &MainWindow::setFanSpeedSettings);

    connect(qApp, &QGuiApplication::saveStateRequest, this, &MainWindow::saveStateRequest);

    MainWindow::setWindowTitle("MSI-LX");
    setMinimumSize(580, 480);
    setAttribute(Qt::WA_Hover, true);
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint |
                   Qt::WindowMinimizeButtonHint | Qt::WindowMaximizeButtonHint |
                   Qt::WindowCloseButtonHint);

    createTitleBarAndMenu();

    Settings s;
    if (s.isValueExist("MainWindow/Width") && s.isValueExist("MainWindow/Height")) {
        const QSize restoredSize = clampWindowSize(
            QSize(s.getValue("MainWindow/Width").toInt(),
                  s.getValue("MainWindow/Height").toInt()));
        MainWindow::resize(restoredSize);
    }

    const bool alwaysOnTop = s.isValueExist("MainWindow/AlwaysOnTop")
        ? s.getValue("MainWindow/AlwaysOnTop").toBool()
        : false;
    setAlwaysOnTop(alwaysOnTop);

    m_closeToTray = s.isValueExist("MainWindow/CloseToTray")
        ? s.getValue("MainWindow/CloseToTray").toBool()
        : true;
    if (m_closeToTrayAction) {
        const QSignalBlocker blocker(m_closeToTrayAction);
        m_closeToTrayAction->setChecked(m_closeToTray);
    }

    if (s.isValueExist("MainWindow/Maximized") &&
        s.getValue("MainWindow/Maximized").toBool()) {
        setWindowState(windowState() | Qt::WindowMaximized);
    }

    qApp->installEventFilter(this);

    createTrayIcon();

    ui->tabWidget->tabBar()->setExpanding(true);
    setTabsEnabled(false);

    QTimer::singleShot(0, this, [this]() {
        if (!operate.isMsiEcLoaded()) {
            qWarning() << "[MainWindow] The msi-ec module is not detected.";
        }

        if (!operate.isEcSysModuleLoaded()) {
            (void)operate.loadEcSysModule();
        }

        (void)operate.updateEcData();
        updateData();
    });

    connect(realtimeUpdateTimer, &QTimer::timeout, this, &MainWindow::realtimeUpdate);
    setUpdateInterval(1000);

    connect(&timerSleepWatcher, &QTimer::timeout, this, &MainWindow::timerSleepTimeout);
    timerSleepWatcher.setInterval(10 * 1000);
    timerSleepWatcher.start();

    QDBusConnection::systemBus().connect(
        "org.freedesktop.login1",
        "/org/freedesktop/login1",
        "org.freedesktop.login1.Manager",
        "PrepareForSleep",
        this,
        SLOT(onPrepareForSleep(bool))
    );

    cpuCheckBoxes = {
        ui->cpu0CheckBox,  ui->cpu1CheckBox,  ui->cpu2CheckBox,  ui->cpu3CheckBox,
        ui->cpu4CheckBox,  ui->cpu5CheckBox,  ui->cpu6CheckBox,  ui->cpu7CheckBox,
        ui->cpu8CheckBox,  ui->cpu9CheckBox,  ui->cpu10CheckBox, ui->cpu11CheckBox,
        ui->cpu12CheckBox, ui->cpu13CheckBox, ui->cpu14CheckBox, ui->cpu15CheckBox,
        ui->cpu16CheckBox, ui->cpu17CheckBox, ui->cpu18CheckBox, ui->cpu19CheckBox,
        ui->cpu20CheckBox, ui->cpu21CheckBox
    };

    for (int i = 1; i <= 21; ++i) {
        connect(cpuCheckBoxes[i], &QCheckBox::clicked, this, [this, i](bool checked) {
            setCpuCoreOnline(i, checked);
        });
    }

    connect(ui->batterySaverRadioButton, &QRadioButton::toggled, this, [this](bool checked) {
        if (checked) applyHardwareProfile(HardwareProfile::BatterySaver);
    });
    connect(ui->balancedProfileRadioButton, &QRadioButton::toggled, this, [this](bool checked) {
        if (checked) applyHardwareProfile(HardwareProfile::Balanced);
    });
    connect(ui->performanceProfileRadioButton, &QRadioButton::toggled, this, [this](bool checked) {
        if (checked) applyHardwareProfile(HardwareProfile::Performance);
    });
    connect(ui->aiModeRadioButton, &QRadioButton::toggled, this, [this](bool checked) {
        if (checked) applyHardwareProfile(HardwareProfile::AIMode);
    });

    connect(&powerMonitor, &PowerMonitor::acDcStateChanged, this, &MainWindow::onAcDcStateChanged);
    connect(&powerMonitor, &PowerMonitor::pCoresStateChanged, this, &MainWindow::updateCpuTopologyState);

    initKeyboardControls();
}

MainWindow::~MainWindow() {
    qApp->removeEventFilter(this);
    delete ui;
}

void MainWindow::setUpdateDataError(bool error) {
    isUpdateDataError = error;
}

void MainWindow::setTabsEnabled(bool enabled) {
    ui->overviewTab->setEnabled(enabled);
    ui->cpuTab->setEnabled(enabled);
    ui->fanControlTab->setEnabled(enabled);
    ui->keyboardTab->setEnabled(true);
}

void MainWindow::startRealtimeUpdate() const {
    realtimeUpdateTimer->start();
}

void MainWindow::stopRealtimeUpdate() const {
    realtimeUpdateTimer->stop();
}

void MainWindow::setUpdateInterval(int msec) const {
    realtimeUpdateTimer->setInterval(msec);
}

void MainWindow::realtimeUpdate() {
    updateData();
    operate.updateEcDataAsync();
}

void MainWindow::updateData() {
    if (!isUpdateDataError && (operate.isMsiEcLoaded() || operate.isEcSysModuleLoaded())) {
        if (!isActive) {
            operate.doProbe();
            setTabsEnabled(true);
            loadConfigs();
            isActive = true;
        }
        operate.tickCustomFanCurves();
        if (!MainWindow::isHidden()) {
            updateWebCamState();
            updateChassisLightState();
            updateCpuTopologyState();
            updateFanLiveStatus();
        }
    } else {
        setTabsEnabled(false);
        isActive = false;
        fan1Curve->clearLiveStatus();
        fan2Curve->clearLiveStatus();
    }
}

void MainWindow::loadConfigs() {
    operate.loadSettings();
    (void)operate.updateEcData();
    updateCoolerBoostState();
    updateChassisLightState();
    updateCpuTopologyState();
    {
        Settings s;
        bool autoDrop = s.isValueExist("Settings/AutoDropPCores") ? s.getValue("Settings/AutoDropPCores").toBool() : false;
        powerMonitor.setAutoDropPCoresEnabled(autoDrop);
        ui->autoDropPCoresCheckBox->setChecked(autoDrop);
    }

    updateProfileUi(operate.getHardwareProfile());
    ui->fanControlTabWidget->setTabEnabled(1, operate.isFan2Support());
    updateFanSpeedSettings();

    if (operate.isUsbPowerShareSupport()) {
        updateUsbPowerShareState();
    } else {
        ui->usbPowerShareCheckBox->setEnabled(false);
    }

    if (operate.isWebCamOffSupport()) {
        updateWebCamState();
    } else {
        ui->webCamCheckBox->setEnabled(false);
    }

    if (operate.isFanModeAdvancedEnabled()) {
        startRealtimeUpdate();
    }
}

void MainWindow::updateUsbPowerShareState() {
    ui->usbPowerShareCheckBox->setChecked(operate.getUsbPowerShareState());
}

void MainWindow::updateWebCamState() const {
    ui->webCamCheckBox->setChecked(operate.getWebCamState());
}

void MainWindow::updateCoolerBoostState() const {
    ui->coolerBoostCheckBox->setChecked(operate.getCoolerBoostState());
    coolerBoostAction->setChecked(operate.getCoolerBoostState());
}

void MainWindow::updateChassisLightState() const {
    if (operate.isChassisLightSupport()) {
        ui->chassisLightCheckBox->setEnabled(true);
        bool state = operate.getChassisLightState();
        if (ui->chassisLightCheckBox->isChecked() != state) {
            QSignalBlocker blocker(ui->chassisLightCheckBox);
            ui->chassisLightCheckBox->setChecked(state);
        }
        if (chassisLightAction && chassisLightAction->isChecked() != state) {
            QSignalBlocker blocker(chassisLightAction);
            chassisLightAction->setChecked(state);
        }
    } else {
        ui->chassisLightCheckBox->setEnabled(false);
        if (chassisLightAction)
            chassisLightAction->setEnabled(false);
    }
}

void MainWindow::updateCpuTopologyState() {
    quint32 mask = operate.getOnlineCpuMask();
    int onlineCount = 0;
    for (int i = 0; i <= 21; ++i) {
        bool online = (mask & (1U << i)) != 0;
        if (online)
            onlineCount++;
        if (i < cpuCheckBoxes.size() && cpuCheckBoxes[i]) {
            if (cpuCheckBoxes[i]->isChecked() != online) {
                QSignalBlocker blocker(cpuCheckBoxes[i]);
                cpuCheckBoxes[i]->setChecked(online);
            }
        }
    }
    ui->activeCoresValueLabel->setText(QString("%1 / 22").arg(onlineCount));
}

void MainWindow::updateFanSpeedSettings() {
    bool advanced = operate.isFanModeAdvancedEnabled() ||
                    operate.getFanMode() == fan_mode::advanced_fan_mode;
    {
        const QSignalBlocker b(ui->advancedFanControlCheckBox);
        ui->advancedFanControlCheckBox->setChecked(advanced);
    }
    ui->fanControlTabWidget->setEnabled(advanced);

    fan1Curve->setPoints(operate.getFan1SpeedSettings(), operate.getFan1TempSettings());
    fan2Curve->setPoints(operate.getFan2SpeedSettings(), operate.getFan2TempSettings());

    checkFanSettingsChanged();
    updateFanLiveStatus();
}

void MainWindow::updateFanLiveStatus() const {
    if (!isActive || isUpdateDataError) {
        fan1Curve->clearLiveStatus();
        fan2Curve->clearLiveStatus();
        return;
    }

    int cpuTemp = operate.getCpuTemp();
    if (cpuTemp >= 0) {
        fan1Curve->setLiveStatus(cpuTemp, operate.getFan1TargetSpeed(), operate.getFan1Rpm());
    } else {
        fan1Curve->clearLiveStatus();
    }

    if (operate.isFan2Support()) {
        int gpuTemp = operate.getGpuTemp();
        if (gpuTemp >= 0) {
            fan2Curve->setLiveStatus(gpuTemp, operate.getFan2TargetSpeed(), operate.getFan2Rpm());
        } else {
            fan2Curve->clearLiveStatus();
        }
    }
}

void MainWindow::setCoolerBoostState(bool enabled) const {
    operate.setCoolerBoostState(enabled);
    if (!enabled)
        operate.tickCustomFanCurves(true);
    if (operate.updateEcData()) {
        updateCoolerBoostState();
        updateFanLiveStatus();
    }
}

void MainWindow::setChassisLightState(bool enabled) const {
    operate.setChassisLightState(enabled);
    if (operate.updateEcData())
        updateChassisLightState();
}

void MainWindow::setCpuCoreOnline(int cpuIndex, bool online) {
    (void)operate.setCpuCoreOnline(cpuIndex, online);
    updateCpuTopologyState();
}

void MainWindow::setFanSpeedSettings() {
    (void)operate.updateEcData();
    operate.setFan1SpeedSettings(fan1Curve->getSpeeds());
    operate.setFan1TempSettings(fan1Curve->getTemps());
    operate.setFan2SpeedSettings(fan2Curve->getSpeeds());
    operate.setFan2TempSettings(fan2Curve->getTemps());
    operate.tickCustomFanCurves(true);
    if (operate.updateEcData()) {
        checkFanSettingsChanged();
        updateFanLiveStatus();
    }
}

void MainWindow::setFanModeAdvanced(bool enabled) const {
    operate.setFanModeAdvanced(enabled);
    (void)operate.updateEcData();
    ui->fanControlTabWidget->setEnabled(enabled);
    if (enabled) {
        startRealtimeUpdate();
        checkFanSettingsChanged();
    } else {
        ui->fanSpeedResetButton->setEnabled(false);
        ui->fanSpeedApplyButton->setEnabled(false);
        if (MainWindow::isHidden())
            stopRealtimeUpdate();
    }
    updateFanLiveStatus();
}

void MainWindow::checkFanSettingsChanged() const {
    bool fanSettingChanged = (fan1Curve->getSpeeds() != operate.getFan1SpeedSettings() ||
                              fan2Curve->getSpeeds() != operate.getFan2SpeedSettings() ||
                              fan1Curve->getTemps()  != operate.getFan1TempSettings()  ||
                              fan2Curve->getTemps()  != operate.getFan2TempSettings());
    ui->fanSpeedApplyButton->setEnabled(fanSettingChanged);
    ui->fanSpeedResetButton->setEnabled(fanSettingChanged);
}

void MainWindow::showEvent(QShowEvent *event) {
    Q_UNUSED(event);
    startRealtimeUpdate();
    updateFanLiveStatus();
    activateWindow();
}

void MainWindow::closeEvent(QCloseEvent *event) {
    if (shouldHideOnClose(m_closeToTray, trayIcon && trayIcon->isVisible())) {
        if (!operate.isFanModeAdvancedEnabled())
            stopRealtimeUpdate();
        MainWindow::hide();
        event->ignore();
        return;
    }
    quitApp();
    event->accept();
}

void MainWindow::changeEvent(QEvent *event) {
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange) {
        const bool maximized = isMaximized();
        if (m_titleBar) {
            m_titleBar->setMaximizedState(maximized);
        }
        if (m_maximizeRestoreAction) {
            m_maximizeRestoreAction->setText(maximized ? tr("Restore") : tr("Maximize"));
        }
        update();
    }
}

void MainWindow::paintEvent(QPaintEvent *event) {
    QMainWindow::paintEvent(event);
    if (!isMaximized() && !isFullScreen()) {
        QPainter painter(this);
        painter.setPen(QPen(palette().color(QPalette::Mid), 1));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(rect().adjusted(0, 0, -1, -1));
    }
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event) {
    if (m_resizing) {
        if (event->type() == QEvent::MouseMove) {
            auto *mouseEvent = static_cast<QMouseEvent *>(event);
            const QPoint delta = mouseEvent->globalPosition().toPoint() - m_resizeStartGlobalPos;
            QRect newGeom = m_resizeStartGeometry;
            const int minW = minimumWidth();
            const int minH = minimumHeight();

            if (m_resizeEdges.testFlag(Qt::LeftEdge)) {
                const int newLeft = qMin(m_resizeStartGeometry.left() + delta.x(),
                                         m_resizeStartGeometry.right() - minW + 1);
                newGeom.setLeft(newLeft);
            } else if (m_resizeEdges.testFlag(Qt::RightEdge)) {
                newGeom.setWidth(qMax(minW, m_resizeStartGeometry.width() + delta.x()));
            }

            if (m_resizeEdges.testFlag(Qt::TopEdge)) {
                const int newTop = qMin(m_resizeStartGeometry.top() + delta.y(),
                                        m_resizeStartGeometry.bottom() - minH + 1);
                newGeom.setTop(newTop);
            } else if (m_resizeEdges.testFlag(Qt::BottomEdge)) {
                newGeom.setHeight(qMax(minH, m_resizeStartGeometry.height() + delta.y()));
            }

            setGeometry(newGeom);
            return true;
        }
        if (event->type() == QEvent::MouseButtonRelease) {
            auto *mouseEvent = static_cast<QMouseEvent *>(event);
            if (mouseEvent->button() == Qt::LeftButton) {
                m_resizing = false;
                m_resizeEdges = Qt::Edges{};
                updateResizeCursor(Qt::Edges{});
                return true;
            }
        }
        return QMainWindow::eventFilter(watched, event);
    }

    auto *widget = qobject_cast<QWidget *>(watched);
    if (!widget || widget->window() != this) {
        return QMainWindow::eventFilter(watched, event);
    }

    if (isMaximized() || isFullScreen()) {
        updateResizeCursor(Qt::Edges{});
        return QMainWindow::eventFilter(watched, event);
    }

    if (watched == this && event->type() == QEvent::HoverMove) {
        auto *hoverEvent = static_cast<QHoverEvent *>(event);
        const QPoint globalPos = mapToGlobal(hoverEvent->position().toPoint());
        const Qt::Edges edges = hitTestWindowEdges(frameGeometry(), globalPos);
        updateResizeCursor(edges);
    } else if (watched == this && event->type() == QEvent::HoverLeave) {
        updateResizeCursor(Qt::Edges{});
    } else if (event->type() == QEvent::MouseMove) {
        auto *mouseEvent = static_cast<QMouseEvent *>(event);
        const Qt::Edges edges = hitTestWindowEdges(frameGeometry(), mouseEvent->globalPosition().toPoint());
        updateResizeCursor(edges);
    } else if (event->type() == QEvent::MouseButtonPress) {
        auto *mouseEvent = static_cast<QMouseEvent *>(event);
        if (mouseEvent->button() == Qt::LeftButton) {
            if (qobject_cast<QAbstractButton *>(widget) && m_titleBar && m_titleBar->isAncestorOf(widget)) {
                return QMainWindow::eventFilter(watched, event);
            }
            const QPoint globalPos = mouseEvent->globalPosition().toPoint();
            const Qt::Edges edges = hitTestWindowEdges(frameGeometry(), globalPos);
            if (edges != Qt::Edges{}) {
                if (windowHandle() && windowHandle()->startSystemResize(edges)) {
                    return true;
                }
                m_resizing = true;
                m_resizeEdges = edges;
                m_resizeStartGlobalPos = globalPos;
                m_resizeStartGeometry = geometry();
                return true;
            }
        }
    } else if (event->type() == QEvent::Leave) {
        updateResizeCursor(Qt::Edges{});
    }

    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::updateResizeCursor(Qt::Edges edges) {
    if (edges == Qt::Edges{}) {
        if (m_hasResizeCursor) {
            unsetCursor();
            m_hasResizeCursor = false;
        }
        return;
    }

    Qt::CursorShape shape = Qt::ArrowCursor;
    if ((edges.testFlag(Qt::LeftEdge) && edges.testFlag(Qt::TopEdge)) ||
        (edges.testFlag(Qt::RightEdge) && edges.testFlag(Qt::BottomEdge))) {
        shape = Qt::SizeFDiagCursor;
    } else if ((edges.testFlag(Qt::RightEdge) && edges.testFlag(Qt::TopEdge)) ||
               (edges.testFlag(Qt::LeftEdge) && edges.testFlag(Qt::BottomEdge))) {
        shape = Qt::SizeBDiagCursor;
    } else if (edges.testFlag(Qt::LeftEdge) || edges.testFlag(Qt::RightEdge)) {
        shape = Qt::SizeHorCursor;
    } else if (edges.testFlag(Qt::TopEdge) || edges.testFlag(Qt::BottomEdge)) {
        shape = Qt::SizeVerCursor;
    }

    setCursor(shape);
    m_hasResizeCursor = true;
}

void MainWindow::createTitleBarAndMenu() {
    m_titleBar = new TitleBar(ui->centralwidget);
    m_titleBar->setTitle(QStringLiteral("MSI-LX"));

    if (ui->gridLayout_3) {
        ui->gridLayout_3->removeWidget(ui->tabWidget);
        ui->gridLayout_3->setContentsMargins(1, 1, 1, 1);
        ui->gridLayout_3->setSpacing(0);
        ui->gridLayout_3->addWidget(m_titleBar, 0, 0);
        ui->gridLayout_3->addWidget(ui->tabWidget, 1, 0);
        ui->gridLayout_3->setRowStretch(0, 0);
        ui->gridLayout_3->setRowStretch(1, 1);
    } else {
        setMenuWidget(m_titleBar);
    }
    m_titleBar->show();

    connect(m_titleBar, &TitleBar::minimizeRequested, this, &MainWindow::showMinimized);
    connect(m_titleBar, &TitleBar::maximizeRestoreRequested, this, [this]() {
        if (isMaximized()) {
            showNormal();
        } else {
            showMaximized();
        }
    });
    connect(m_titleBar, &TitleBar::closeRequested, this, &MainWindow::close);

    m_titleMenu = new QMenu(this);

    QMenu *windowSizeMenu = m_titleMenu->addMenu(tr("Window Size"));
    windowSizeMenu->addAction(tr("Compact (580 × 480)"), this, [this]() {
        applyWindowSizePreset(QSize(580, 480));
    });
    windowSizeMenu->addAction(tr("Medium (760 × 580)"), this, [this]() {
        applyWindowSizePreset(QSize(760, 580));
    });
    windowSizeMenu->addAction(tr("Large (960 × 700)"), this, [this]() {
        applyWindowSizePreset(QSize(960, 700));
    });
    windowSizeMenu->addSeparator();
    m_maximizeRestoreAction = windowSizeMenu->addAction(
        isMaximized() ? tr("Restore") : tr("Maximize"), this, [this]() {
            if (isMaximized()) {
                showNormal();
            } else {
                showMaximized();
            }
        });
    windowSizeMenu->addAction(tr("Reset to Default (580 × 480)"), this, [this]() {
        applyWindowSizePreset(QSize(580, 480));
    });

    QMenu *appearanceMenu = m_titleMenu->addMenu(tr("Appearance"));
    m_themeActionGroup = new QActionGroup(this);
    m_themeActionGroup->setExclusive(true);

    auto addThemeAction = [&](const QString &label, AppTheme theme) {
        QAction *act = appearanceMenu->addAction(label);
        act->setCheckable(true);
        act->setChecked(ThemeManager::currentTheme() == theme);
        m_themeActionGroup->addAction(act);
        connect(act, &QAction::triggered, this, [this, theme]() {
            applyThemeSelection(theme);
        });
    };
    addThemeAction(tr("System Default"), AppTheme::System);
    addThemeAction(tr("Dark"), AppTheme::Dark);
    addThemeAction(tr("Light"), AppTheme::Light);

    m_titleMenu->addSeparator();

    m_alwaysOnTopAction = m_titleMenu->addAction(tr("Always on Top"));
    m_alwaysOnTopAction->setCheckable(true);
    connect(m_alwaysOnTopAction, &QAction::toggled, this, &MainWindow::setAlwaysOnTop);

    m_closeToTrayAction = m_titleMenu->addAction(tr("Close Button Minimizes to Tray"));
    m_closeToTrayAction->setCheckable(true);
    m_closeToTrayAction->setChecked(m_closeToTray);
    connect(m_closeToTrayAction, &QAction::toggled, this, &MainWindow::setCloseToTray);

    m_titleMenu->addSeparator();

    m_titleMenu->addAction(tr("Hardware Status && About..."), this, &MainWindow::showStatusDialog);
    m_titleMenu->addAction(tr("Quit MSI-LX"), this, &MainWindow::quitApp);

    m_titleBar->setMenu(m_titleMenu);
}

void MainWindow::applyWindowSizePreset(const QSize &size) {
    applyFramelessPresetSize(this, size);
    update();
}

void MainWindow::applyThemeSelection(AppTheme theme) {
    Settings::setValue("Appearance/Theme", ThemeManager::toString(theme));
    ThemeManager::applyTheme(theme);
    update();
}

void MainWindow::setAlwaysOnTop(bool enabled) {
    m_alwaysOnTop = enabled;
    Settings::setValue("MainWindow/AlwaysOnTop", enabled);
    if (m_alwaysOnTopAction) {
        const QSignalBlocker blocker(m_alwaysOnTopAction);
        m_alwaysOnTopAction->setChecked(enabled);
    }

    const bool currentlyOnTop = windowFlags().testFlag(Qt::WindowStaysOnTopHint);
    if (currentlyOnTop != enabled) {
        const bool wasVisible = isVisible();
        const bool wasMaximized = isMaximized();
        const QRect normalGeom = wasMaximized && normalGeometry().isValid() ? normalGeometry() : geometry();
        setWindowFlag(Qt::WindowStaysOnTopHint, enabled);
        if (wasVisible) {
            show();
            if (wasMaximized) {
                showMaximized();
            } else {
                setGeometry(normalGeom);
            }
        }
    }
}

void MainWindow::setCloseToTray(bool enabled) {
    m_closeToTray = enabled;
    Settings::setValue("MainWindow/CloseToTray", enabled);
    if (m_closeToTrayAction) {
        const QSignalBlocker blocker(m_closeToTrayAction);
        m_closeToTrayAction->setChecked(enabled);
    }
}

void MainWindow::showStatusDialog() {
    auto provider = [this]() -> HardwareStatusSnapshot {
        HardwareStatusSnapshot snap;
        snap.appVersion = QStringLiteral(MSI_LX_VERSION);
        snap.msiEcLoaded = operate.isMsiEcLoaded();
        snap.ecFirmwareVersion = operate.getEcFirmwareVersion();
        snap.ecFirmwareReleaseDate = operate.getEcFirmwareReleaseDate();
        snap.ecSysLoaded = operate.isEcSysModuleLoaded();
        snap.helperConnected = operate.isHelperConnected();
        snap.hidKeyboardConnected = klcController.isConnected();
        snap.hwmonAvailable = operate.isHwmonAvailable();
        snap.activeProfileName = Operate::hardwareProfileLabel(operate.getHardwareProfile());
        snap.cpuTempC = operate.getCpuTemp();
        snap.gpuTempC = operate.getGpuTemp();
        snap.fan1Rpm = operate.getFan1Rpm();
        snap.fan2Rpm = operate.getFan2Rpm();
        snap.totalThreads = static_cast<int>(cpuCheckBoxes.size());
        const quint32 onlineMask = operate.getOnlineCpuMask();
        snap.onlineThreads = onlineMask == 0 ? -1 : static_cast<int>(std::popcount(onlineMask));
        snap.configPath = QSettings(Settings::storageName()).fileName();
        return snap;
    };

    StatusDialog dlg(provider, this);
    dlg.exec();
}

void MainWindow::quitApp() const {
    stopRealtimeUpdate();
    operate.restoreHardwareFanCurves();
    operate.closeHelperApp();
    const QSize normalSize = !isMaximized()
        ? size()
        : (normalGeometry().isValid() ? normalGeometry().size() : size());
    Settings::setValue("MainWindow/Width", normalSize.width());
    Settings::setValue("MainWindow/Height", normalSize.height());
    Settings::setValue("MainWindow/Maximized", isMaximized());
    (void)QCoreApplication::quit();
}

void MainWindow::timerSleepTimeout() {
    qint64 timeNow = QDateTime::currentMSecsSinceEpoch();
    if (timeLastWatcherInterval == 0) {
        timeLastWatcherInterval = timeNow;
        return;
    }
    qint64 msecsSinceTimeout = timeNow - timeLastWatcherInterval;
    timeLastWatcherInterval = timeNow;
    if (msecsSinceTimeout > timerSleepWatcher.interval() + 5000) {
        qInfo() << "[MainWindow] Fallback wake detection triggered (" << msecsSinceTimeout << "ms elapsed).";
        operate.handleWakeEvent();
        updateCpuTopologyState();
        updateFanLiveStatus();
    }
}

void MainWindow::onPrepareForSleep(bool goingToSleep) {
    if (goingToSleep) {
        qInfo() << "[MainWindow] System is preparing for sleep. Safely suspending hardware control...";
        klcController.pauseForSleep();

        operate.setFanControlPaused(true);
        if (realtimeUpdateTimer)
            realtimeUpdateTimer->stop();
        operate.restoreHardwareFanCurves();
        timerSleepWatcher.stop();

        preSleepCpuMask = operate.getOnlineCpuMask();
        (void)operate.setCpuCoresMask(0x3FFFFF);

        if (operate.isSuperBatterySupport()) {
            operate.setSuperBatteryState(false);
        }
        if (operate.isShiftModeSupport()) {
            operate.setShiftMode(shift_mode::comfort_mode);
        }

        (void)operate.setDgpuPciStateAdvanced(true, 60, false);
    } else {
        qInfo() << "[MainWindow] System resumed from sleep. Scheduling hardware reinitialization in 1500ms...";
        QTimer::singleShot(1500, this, [this]() {
            qInfo() << "[MainWindow] Restoring hardware controls after resume...";

            klcController.resumeFromSleep();

            timeLastWatcherInterval = QDateTime::currentMSecsSinceEpoch();
            if (realtimeUpdateTimer && (!MainWindow::isHidden() || operate.isFanModeAdvancedEnabled()))
                realtimeUpdateTimer->start();
            timerSleepWatcher.start();

            applyHardwareProfile(operate.getHardwareProfile());
            operate.handleWakeEvent();
            if (preSleepCpuMask != 0 && preSleepCpuMask != 0x3FFFFF) {
                (void)operate.setCpuCoresMask(preSleepCpuMask);
            }
            updateCpuTopologyState();

            operate.restoreChassisLightState();
            updateChassisLightState();

            if (operate.updateEcData())
                updateData();
            updateFanLiveStatus();

            qInfo() << "[MainWindow] Hardware control restored successfully.";
        });
    }
}

void MainWindow::on_usbPowerShareCheckBox_clicked(bool checked) const {
    operate.setUsbPowerShareState(checked);
}

void MainWindow::on_webCamCheckBox_clicked(bool checked) const {
    operate.setWebCamState(checked);
    if (operate.updateEcData()) {
        updateWebCamState();
    }
}

void MainWindow::on_chassisLightCheckBox_clicked(bool checked) const {
    setChassisLightState(checked);
}

void MainWindow::on_coolerBoostCheckBox_clicked(bool checked) const {
    if (operate.getCoolerBoostState() != checked)
        setCoolerBoostState(checked);
}

void MainWindow::on_allCoresOnlineButton_clicked() {
    (void)operate.setCpuCoresMask(0x3FFFFF);
    updateCpuTopologyState();
}

void MainWindow::on_dropPCoresButton_clicked() {
    quint32 mask = (operate.getOnlineCpuMask() & ~0x00000FFE) | 1U;
    (void)operate.setCpuCoresMask(mask);
    updateCpuTopologyState();
}

void MainWindow::on_autoDropPCoresCheckBox_toggled(bool checked) {
    powerMonitor.setAutoDropPCoresEnabled(checked);
    Settings::setValue("Settings/AutoDropPCores", checked);
}

void MainWindow::onAcDcStateChanged(bool onBattery) {
    Q_UNUSED(onBattery);
    updateCpuTopologyState();
}

void MainWindow::iconActivated(QSystemTrayIcon::ActivationReason reason) {
    switch (reason) {
        case QSystemTrayIcon::Trigger:
        case QSystemTrayIcon::DoubleClick:
            if (!MainWindow::isHidden()) {
                MainWindow::close();
            } else {
                MainWindow::showNormal();
            }
            break;
        case QSystemTrayIcon::MiddleClick:
            break;
        default:;
    }
}

void MainWindow::createTrayIcon() {
    createActions();

    profileTrayMenu = new QMenu(tr("Hardware Profiles"), this);
    profileTrayMenu->addAction(batterySaverAction);
    profileTrayMenu->addAction(balancedAction);
    profileTrayMenu->addAction(performanceAction);
    profileTrayMenu->addAction(aiModeAction);

    fanTrayMenu = new QMenu(tr("Cooling"));
    fanTrayMenu->addAction(coolerBoostAction);
    if (chassisLightAction)
        fanTrayMenu->addAction(chassisLightAction);

    trayIconMenu = new QMenu(this);
    trayIconMenu->addAction(restoreAction);
    trayIconMenu->addSeparator();
    trayIconMenu->addMenu(profileTrayMenu);
    trayIconMenu->addMenu(fanTrayMenu);
    trayIconMenu->addSeparator();
    trayIconMenu->addAction(quitAction);

    trayIcon = new QSystemTrayIcon(this);
    trayIcon->setContextMenu(trayIconMenu);
    auto icon = QIcon::fromTheme("application-x-executable", style()->standardIcon(QStyle::SP_ComputerIcon));
    trayIcon->setIcon(icon);
    trayIcon->setToolTip("MSI-LX");

    trayIcon->show();

    connect(trayIcon, &QSystemTrayIcon::activated, this, &MainWindow::iconActivated);
}

void MainWindow::createActions() {
    restoreAction = new QAction(tr("Show"), this);
    connect(restoreAction, &QAction::triggered, this, &MainWindow::showNormal);

    profileActionGroup = new QActionGroup(this);

    batterySaverAction = new QAction(tr("Battery Saver (15W / 7 Cores [P0 + 4 E + 2 LP-E] / dGPU Low Power)"), this);
    batterySaverAction->setCheckable(true);
    batterySaverAction->setActionGroup(profileActionGroup);
    connect(batterySaverAction, &QAction::triggered, this, [this]() {
        applyHardwareProfile(HardwareProfile::BatterySaver);
    });

    balancedAction = new QAction(tr("Balanced (20W / 12 Cores / dGPU Off)"), this);
    balancedAction->setCheckable(true);
    balancedAction->setActionGroup(profileActionGroup);
    connect(balancedAction, &QAction::triggered, this, [this]() {
        applyHardwareProfile(HardwareProfile::Balanced);
    });

    performanceAction = new QAction(tr("Performance (110W / 22 Cores / dGPU 90W)"), this);
    performanceAction->setCheckable(true);
    performanceAction->setActionGroup(profileActionGroup);
    connect(performanceAction, &QAction::triggered, this, [this]() {
        applyHardwareProfile(HardwareProfile::Performance);
    });

    aiModeAction = new QAction(tr("AI Mode (110W / 22 Cores / dGPU Locked)"), this);
    aiModeAction->setCheckable(true);
    aiModeAction->setActionGroup(profileActionGroup);
    connect(aiModeAction, &QAction::triggered, this, [this]() {
        applyHardwareProfile(HardwareProfile::AIMode);
    });

    coolerBoostAction = new QAction(tr("Cooler Boost"), this);
    coolerBoostAction->setCheckable(true);
    connect(coolerBoostAction, &QAction::triggered, this, &MainWindow::setCoolerBoostState);

    chassisLightAction = new QAction(tr("Chassis Light"), this);
    chassisLightAction->setCheckable(true);
    connect(chassisLightAction, &QAction::triggered, this, &MainWindow::setChassisLightState);

    quitAction = new QAction(tr("Quit"), this);
    connect(quitAction, &QAction::triggered, this, &MainWindow::quitApp);
}

void MainWindow::applyHardwareProfile(HardwareProfile profile) {
    operate.setHardwareProfile(profile);
    (void)operate.updateEcData();
    updateProfileUi(profile);
    updateCpuTopologyState();
    updateChassisLightState();
}

void MainWindow::updateProfileUi(HardwareProfile profile) {
    const QSignalBlocker b1(ui->batterySaverRadioButton);
    const QSignalBlocker b2(ui->balancedProfileRadioButton);
    const QSignalBlocker b3(ui->performanceProfileRadioButton);
    const QSignalBlocker b4(ui->aiModeRadioButton);

    ui->batterySaverRadioButton->setChecked(profile == HardwareProfile::BatterySaver);
    ui->balancedProfileRadioButton->setChecked(profile == HardwareProfile::Balanced);
    ui->performanceProfileRadioButton->setChecked(profile == HardwareProfile::Performance);
    ui->aiModeRadioButton->setChecked(profile == HardwareProfile::AIMode);

    if (batterySaverAction) {
        QSignalBlocker b(batterySaverAction);
        batterySaverAction->setChecked(profile == HardwareProfile::BatterySaver);
    }
    if (balancedAction) {
        QSignalBlocker b(balancedAction);
        balancedAction->setChecked(profile == HardwareProfile::Balanced);
    }
    if (performanceAction) {
        QSignalBlocker b(performanceAction);
        performanceAction->setChecked(profile == HardwareProfile::Performance);
    }
    if (aiModeAction) {
        QSignalBlocker b(aiModeAction);
        aiModeAction->setChecked(profile == HardwareProfile::AIMode);
    }
}

void MainWindow::saveStateRequest(QSessionManager &sessionManager) {
    sessionManager.setRestartHint(QSessionManager::RestartNever);
}

void MainWindow::updateColorChip(QLabel *label, QLabel *hexLabel, const QColor &color) {
    if (!label || !color.isValid()) return;
    QString hex = color.name(QColor::HexRgb).toUpper();
    label->setStyleSheet(QString("background-color: %1; border-radius: 4px; border: 1px solid #666;").arg(hex));
    if (hexLabel) {
        hexLabel->setText(hex);
    }
}

void MainWindow::rebuildKeyboardModeCombo(const QString &preferredTag) {
    if (m_baseKeyboardEffects.isEmpty()) {
        static constexpr KeyboardLightingMode kUiOrder[] = {
            KeyboardLightingMode::Static,
            KeyboardLightingMode::Reactive,
            KeyboardLightingMode::RainbowWave,
            KeyboardLightingMode::RainbowVortex,
            KeyboardLightingMode::ReactiveRipple,
            KeyboardLightingMode::Firestorm,
            KeyboardLightingMode::Aurora,
            KeyboardLightingMode::Ambient,
            KeyboardLightingMode::Off
        };
        const int uiCount = ui->keyboardModeComboBox->count();
        const int orderCount = static_cast<int>(sizeof(kUiOrder) / sizeof(kUiOrder[0]));
        for (int i = 0; i < uiCount; ++i) {
            const int modeId = (i < orderCount) ? static_cast<int>(kUiOrder[i]) : i;
            m_baseKeyboardEffects.append({ui->keyboardModeComboBox->itemText(i), modeId});
        }
    }

    QString targetTag = preferredTag;
    if (targetTag.isEmpty()) {
        const QString activePerKey = KeyboardLayoutStore::activePerKeyEffectMode();
        if (!activePerKey.isEmpty()) {
            targetTag = QString("perkey:%1").arg(activePerKey);
        } else {
            targetTag = ui->keyboardModeComboBox->currentData(Qt::UserRole).toString();
            if (targetTag.isEmpty()) {
                targetTag = QString("effect:%1").arg(static_cast<int>(KeyboardLightingMode::Static));
            }
        }
    }

    QStringList customModes = KeyboardLayoutStore::customColorModeNames();
    const QString activeCustom = KeyboardLayoutStore::activePerKeyEffectMode();
    if (!activeCustom.isEmpty() && !customModes.contains(activeCustom)) {
        customModes.prepend(activeCustom);
    }

    {
        const QSignalBlocker blocker(ui->keyboardModeComboBox);
        ui->keyboardModeComboBox->clear();

        for (const auto &entry : m_baseKeyboardEffects) {
            ui->keyboardModeComboBox->addItem(entry.first, QString("effect:%1").arg(entry.second));
        }

        if (!customModes.isEmpty()) {
            ui->keyboardModeComboBox->insertSeparator(ui->keyboardModeComboBox->count());
            for (const QString &name : customModes) {
                ui->keyboardModeComboBox->addItem(tr("Per-Key: %1").arg(name), QString("perkey:%1").arg(name));
            }
        }

        int idx = ui->keyboardModeComboBox->findData(targetTag);
        if (idx < 0) {
            idx = 0;
        }
        ui->keyboardModeComboBox->setCurrentIndex(idx);
    }

    on_keyboardModeComboBox_currentIndexChanged(ui->keyboardModeComboBox->currentIndex());
}

void MainWindow::initKeyboardControls() {
    Settings s;
    int mode = s.isValueExist("Keyboard/Mode") ? s.getValue("Keyboard/Mode").toInt() : 0;
    mode = qBound(0, mode, static_cast<int>(KeyboardLightingMode::Ambient));
    QString activeCustomMode = KeyboardLayoutStore::activePerKeyEffectMode();
    QString primaryHex = s.isValueExist("Keyboard/PrimaryColor") ? s.getValue("Keyboard/PrimaryColor").toString() : "#F527C5";
    QString secondaryHex = s.isValueExist("Keyboard/SecondaryColor") ? s.getValue("Keyboard/SecondaryColor").toString() : "#EDA3FF";
    int brightness = s.isValueExist("Keyboard/Brightness") ? s.getValue("Keyboard/Brightness").toInt() : 100;
    int speedVal = s.isValueExist("Keyboard/SpeedVal") ? s.getValue("Keyboard/SpeedVal").toInt() : 15;
    QString screenCastToken = s.isValueExist("Keyboard/ScreenCastRestoreToken")
                                  ? s.getValue("Keyboard/ScreenCastRestoreToken").toString()
                                  : QString();

    QColor primary(primaryHex);
    QColor secondary(secondaryHex);
    auto lightingMode = static_cast<KeyboardLightingMode>(mode);

    {
        const QSignalBlocker b2(ui->keyboardBrightnessSlider);
        const QSignalBlocker b3(ui->keyboardSpeedSlider);

        ui->keyboardBrightnessSlider->setValue(brightness);
        ui->keyboardBrightnessValueLabel->setText(QString("%1%").arg(brightness));
        ui->keyboardSpeedSlider->setValue(speedVal);
        ui->keyboardSpeedValueLabel->setText(QString::number(speedVal / 10.0, 'f', 1) + "s");
    }

    klcController.setPrimaryColor(primary);
    updateColorChip(ui->keyboardPrimaryColorPreview, ui->keyboardPrimaryColorHexLabel, primary);
    klcController.setSecondaryColor(secondary);
    updateColorChip(ui->keyboardSecondaryColorPreview, ui->keyboardSecondaryColorHexLabel, secondary);
    klcController.setBrightness(brightness);
    klcController.setSpeed(speedVal / 10.0);
    klcController.setScreenCastRestoreToken(screenCastToken);
    ui->keyboardAmbientStatusLabel->hide();

    connect(&klcController, &KlcController::brightnessChanged, this, [this](int newBrightness) {
        ui->keyboardBrightnessSlider->blockSignals(true);
        ui->keyboardBrightnessSlider->setValue(newBrightness);
        ui->keyboardBrightnessSlider->blockSignals(false);
        ui->keyboardBrightnessValueLabel->setText(QString("%1%").arg(newBrightness));
        Settings::setValue("Keyboard/Brightness", newBrightness);
    });
    connect(&klcController, &KlcController::screenCastRestoreTokenChanged, this, [](const QString &token) {
        Settings::setValue("Keyboard/ScreenCastRestoreToken", token);
    });
    connect(&klcController, &KlcController::ambientStatusChanged, this, [this](const QString &status) {
        ui->keyboardAmbientStatusLabel->setStyleSheet(QString());
        ui->keyboardAmbientStatusLabel->setText(status);
        ui->keyboardAmbientStatusLabel->show();
    });
    connect(&klcController, &KlcController::ambientFailed, this, [this](const QString &reason) {
        ui->keyboardAmbientStatusLabel->setStyleSheet(QStringLiteral("color: palette(link);"));
        ui->keyboardAmbientStatusLabel->setText(reason);
        ui->keyboardAmbientStatusLabel->show();
    });

    bool connected = klcController.initialize();
    Q_UNUSED(connected);

    const QString initialTag = activeCustomMode.isEmpty()
                                   ? QString("effect:%1").arg(mode)
                                   : QString("perkey:%1").arg(activeCustomMode);
    rebuildKeyboardModeCombo(initialTag);

    if (!activeCustomMode.isEmpty()) {
        const KeyboardLayoutPreset layout = KeyboardLayoutStore::loadPresetOrDefault(KeyboardLayoutStore::activePresetName());
        const QMap<int, QColor> keyColors = KeyboardLayoutStore::resolveColorMode(activeCustomMode, layout.keys);
        klcController.setCustomProfile(keyColors);
        klcController.apply();
    } else {
        klcController.setLightingMode(lightingMode);
        if (lightingMode != KeyboardLightingMode::Static) {
            klcController.apply();
        }
    }
}

void MainWindow::on_keyboardModeComboBox_currentIndexChanged(int index) {
    if (index < 0) return;
    const QString tag = ui->keyboardModeComboBox->itemData(index, Qt::UserRole).toString();
    const bool isPerKey = tag.startsWith(QStringLiteral("perkey:"));

    bool isDualColor = false;
    bool usesPrimaryColor = false;
    bool isDynamic = false;

    if (isPerKey) {
        const QString modeName = tag.mid(7);
        const KeyboardLayoutPreset layout = KeyboardLayoutStore::loadPresetOrDefault(KeyboardLayoutStore::activePresetName());
        const QMap<int, QColor> keyColors = KeyboardLayoutStore::resolveColorMode(modeName, layout.keys);
        klcController.setCustomProfile(keyColors);
        ui->labelSpeed->setText(tr("Animation Speed / Fade:"));
        ui->keyboardAmbientStatusLabel->hide();
    } else {
        const int modeIdx = tag.startsWith(QStringLiteral("effect:")) ? tag.mid(7).toInt() : index;
        auto mode = static_cast<KeyboardLightingMode>(qBound(0, modeIdx, static_cast<int>(KeyboardLightingMode::Ambient)));
        klcController.setLightingMode(mode);

        isDualColor = (mode == KeyboardLightingMode::Reactive ||
                       mode == KeyboardLightingMode::ReactiveRipple);
        usesPrimaryColor = (mode == KeyboardLightingMode::Static || isDualColor);
        isDynamic = (mode != KeyboardLightingMode::Static &&
                     mode != KeyboardLightingMode::Off);
        ui->labelSpeed->setText(mode == KeyboardLightingMode::Ambient
                                    ? tr("Sync Smoothing / Fade:")
                                    : tr("Animation Speed / Fade:"));
        if (mode == KeyboardLightingMode::Ambient) {
            if (ui->keyboardAmbientStatusLabel->text().isEmpty()) {
                ui->keyboardAmbientStatusLabel->setStyleSheet(QString());
                ui->keyboardAmbientStatusLabel->setText(
                    tr("Samples monitor colors in real time across your keyboard layout. Click Apply Lighting to start."));
            }
            ui->keyboardAmbientStatusLabel->show();
        } else {
            ui->keyboardAmbientStatusLabel->hide();
        }
    }

    ui->keyboardPrimaryColorButton->setEnabled(usesPrimaryColor);
    ui->keyboardPrimaryColorPreview->setEnabled(usesPrimaryColor);
    ui->keyboardPrimaryColorHexLabel->setEnabled(usesPrimaryColor);

    ui->keyboardSecondaryColorButton->setEnabled(isDualColor);
    ui->keyboardSecondaryColorPreview->setEnabled(isDualColor);
    ui->keyboardSecondaryColorHexLabel->setEnabled(isDualColor);

    ui->keyboardSpeedSlider->setEnabled(isDynamic);
    ui->keyboardSpeedValueLabel->setEnabled(isDynamic);
}

void MainWindow::on_keyboardPrimaryColorButton_clicked() {
    QColor col = QColorDialog::getColor(klcController.getPrimaryColor(), this, tr("Select Primary / Base Color"));
    if (col.isValid()) {
        klcController.setPrimaryColor(col);
        updateColorChip(ui->keyboardPrimaryColorPreview, ui->keyboardPrimaryColorHexLabel, col);
    }
}

void MainWindow::on_keyboardSecondaryColorButton_clicked() {
    QColor col = QColorDialog::getColor(klcController.getSecondaryColor(), this, tr("Select Active / Keypress Color"));
    if (col.isValid()) {
        klcController.setSecondaryColor(col);
        updateColorChip(ui->keyboardSecondaryColorPreview, ui->keyboardSecondaryColorHexLabel, col);
    }
}

void MainWindow::on_keyboardBrightnessSlider_valueChanged(int value) {
    ui->keyboardBrightnessValueLabel->setText(QString("%1%").arg(value));
    klcController.setBrightness(value);
}

void MainWindow::on_keyboardSpeedSlider_valueChanged(int value) {
    ui->keyboardSpeedValueLabel->setText(QString::number(value / 10.0, 'f', 1) + "s");
    klcController.setSpeed(value / 10.0);
}

void MainWindow::on_keyboardApplyButton_clicked() {
    const QString tag = ui->keyboardModeComboBox->currentData(Qt::UserRole).toString();
    const int brightness = ui->keyboardBrightnessSlider->value();
    const int speedVal = ui->keyboardSpeedSlider->value();
    const QString primaryHex = klcController.getPrimaryColor().name(QColor::HexRgb).toUpper();
    const QString secondaryHex = klcController.getSecondaryColor().name(QColor::HexRgb).toUpper();

    Settings::setValue("Keyboard/PrimaryColor", primaryHex);
    Settings::setValue("Keyboard/SecondaryColor", secondaryHex);
    Settings::setValue("Keyboard/Brightness", brightness);
    Settings::setValue("Keyboard/SpeedVal", speedVal);

    klcController.setBrightness(brightness);
    klcController.setSpeed(speedVal / 10.0);

    if (tag.startsWith(QStringLiteral("perkey:"))) {
        const QString perKeyName = tag.mid(7);
        Settings::setValue("Keyboard/Mode", static_cast<int>(KeyboardLightingMode::Static));
        KeyboardLayoutStore::setActivePerKeyEffectMode(perKeyName);
        const KeyboardLayoutPreset layout = KeyboardLayoutStore::loadPresetOrDefault(KeyboardLayoutStore::activePresetName());
        const QMap<int, QColor> keyColors = KeyboardLayoutStore::resolveColorMode(perKeyName, layout.keys);
        klcController.applyCustomProfile(keyColors, true);
        return;
    }

    const int modeIdx = tag.startsWith(QStringLiteral("effect:")) ? tag.mid(7).toInt() : ui->keyboardModeComboBox->currentIndex();
    Settings::setValue("Keyboard/Mode", modeIdx);
    KeyboardLayoutStore::setActivePerKeyEffectMode({});
    klcController.clearCustomProfile();
    klcController.setLightingMode(static_cast<KeyboardLightingMode>(modeIdx));
    klcController.apply();
}

void MainWindow::on_keyboardTurnOffButton_clicked() {
    const int offIdx = ui->keyboardModeComboBox->findData(
        QString("effect:%1").arg(static_cast<int>(KeyboardLightingMode::Off)));
    if (offIdx >= 0) {
        ui->keyboardModeComboBox->setCurrentIndex(offIdx);
    }
    Settings::setValue("Keyboard/Mode", static_cast<int>(KeyboardLightingMode::Off));
    KeyboardLayoutStore::setActivePerKeyEffectMode({});
    klcController.turnOff();
}

void MainWindow::on_perKeyStudioButton_clicked() {
    PerKeyStudioDialog dlg(this, &klcController);
    connect(&dlg, &PerKeyStudioDialog::effectModeApplied, this, [this](const QString &modeName) {
        rebuildKeyboardModeCombo(QString("perkey:%1").arg(modeName));
    });
    connect(&dlg, &PerKeyStudioDialog::effectModeListChanged, this, [this]() {
        rebuildKeyboardModeCombo();
    });
    dlg.exec();
    rebuildKeyboardModeCombo();
}
