#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include "operate.h"
#include "powermonitor.h"
#include "fancurvewidget.h"
#include "keyboard/klc_controller.h"
#include <QCloseEvent>
#include <QDBusPendingCallWatcher>
#include <QMainWindow>
#include <QSystemTrayIcon>
#include <QtWidgets>

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindow;
}
QT_END_NAMESPACE

class MainWindow : public QMainWindow {
  Q_OBJECT

public:
  explicit MainWindow(QWidget *parent = nullptr);
  ~MainWindow();
  void updateData();
  static void setUpdateDataError(bool error);

private:
  Ui::MainWindow *ui;

  void setTabsEnabled(bool enabled);
  void startRealtimeUpdate() const;
  void stopRealtimeUpdate() const;
  void setUpdateInterval(int msec) const;
  void realtimeUpdate();
  void loadConfigs();

  void updateUsbPowerShareState();
  void updateWebCamState() const;
  void updateCoolerBoostState() const;
  void updateChassisLightState() const;
  void updateCpuTopologyState();
  void updateFanSpeedSettings();
  void updateFanLiveStatus() const;

  void setCoolerBoostState(bool enabled) const;
  void setChassisLightState(bool enabled) const;
  void setCpuCoreOnline(int cpuIndex, bool online);

  void applyHardwareProfile(HardwareProfile profile);
  void updateProfileUi(HardwareProfile profile);

  void setFanSpeedSettings();
  void setFanModeAdvanced(bool enabled) const;
  void checkFanSettingsChanged() const;

  FanCurveWidget *fan1Curve = nullptr;
  FanCurveWidget *fan2Curve = nullptr;

  void showEvent(QShowEvent *event);
  void closeEvent(QCloseEvent *event);
  void quitApp() const;

  QTimer timerSleepWatcher;
  qint64 timeLastWatcherInterval = 0;
  quint32 preSleepCpuMask = 0;
  void timerSleepTimeout();

  void createTrayIcon();
  void createActions();
  void iconActivated(QSystemTrayIcon::ActivationReason reason);
  void saveStateRequest(QSessionManager &sessionManager);

  QSystemTrayIcon *trayIcon = nullptr;
  QMenu *trayIconMenu = nullptr;
  QMenu *fanTrayMenu = nullptr;

  QAction *coolerBoostAction = nullptr;
  QAction *chassisLightAction = nullptr;

  QMenu *profileTrayMenu = nullptr;
  QActionGroup *profileActionGroup = nullptr;
  QAction *batterySaverAction = nullptr;
  QAction *balancedAction = nullptr;
  QAction *performanceAction = nullptr;
  QAction *aiModeAction = nullptr;

  QAction *restoreAction = nullptr;
  QAction *quitAction = nullptr;

  PowerMonitor powerMonitor;
  QList<QCheckBox *> cpuCheckBoxes;

  KlcController klcController;
  void initKeyboardControls();
  void updateColorChip(QLabel *label, QLabel *hexLabel, const QColor &color);

private slots:
  void on_usbPowerShareCheckBox_clicked(bool checked) const;
  void on_webCamCheckBox_clicked(bool checked) const;
  void on_chassisLightCheckBox_clicked(bool checked) const;
  void on_coolerBoostCheckBox_clicked(bool checked) const;

  void on_allCoresOnlineButton_clicked();
  void on_dropPCoresButton_clicked();
  void on_autoDropPCoresCheckBox_toggled(bool checked);
  void onAcDcStateChanged(bool onBattery);

  void on_keyboardModeComboBox_currentIndexChanged(int index);
  void on_keyboardPrimaryColorButton_clicked();
  void on_keyboardSecondaryColorButton_clicked();
  void on_keyboardBrightnessSlider_valueChanged(int value);
  void on_keyboardSpeedSlider_valueChanged(int value);
  void on_keyboardApplyButton_clicked();
  void on_keyboardTurnOffButton_clicked();
  void on_perKeyStudioButton_clicked();
  void onPrepareForSleep(bool goingToSleep);
};

#endif
