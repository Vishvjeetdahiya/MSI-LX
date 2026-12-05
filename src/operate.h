#ifndef OPERATE_H
#define OPERATE_H

#include <QString>
#include <QVector>
#include <cstdint>

enum class shift_mode {
  eco_mode,
  comfort_mode,
  sport_mode,
  turbo_mode,
  unknown_mode
};

enum class fan_mode {
  auto_fan_mode,
  silent_fan_mode,
  basic_fan_mode,
  advanced_fan_mode,
  unknown_fan_mode
};

enum class HardwareProfile {
  BatterySaver = 0,
  Balanced = 1,
  Performance = 2,
  AIMode = 3
};

class Operate {
public:
  Operate();
  void closeHelperApp() const;
  [[nodiscard]] bool isEcSysModuleLoaded() const;
  [[nodiscard]] bool isMsiEcLoaded() const;
  [[nodiscard]] bool loadEcSysModule() const;
  [[nodiscard]] bool updateEcData() const;
  void updateEcDataAsync() const;
  bool doProbe() const;
  [[nodiscard]] bool isFan2Support() const;
  [[nodiscard]] QVector<int> getFan1SpeedSettings() const;
  [[nodiscard]] QVector<int> getFan2SpeedSettings() const;
  [[nodiscard]] QVector<int> getFan1TempSettings() const;
  [[nodiscard]] QVector<int> getFan2TempSettings() const;

  [[nodiscard]] bool getUsbPowerShareState() const;
  [[nodiscard]] bool getWebCamState() const;
  [[nodiscard]] bool getCoolerBoostState() const;
  [[nodiscard]] fan_mode getFanMode() const;

  void setUsbPowerShareState(bool enabled) const;
  void setWebCamState(bool enabled) const;
  void setCoolerBoostState(bool enabled) const;
  void setFan1SpeedSettings(QVector<int> value);
  void setFan2SpeedSettings(QVector<int> value);
  void setFan1TempSettings(QVector<int> value);
  void setFan2TempSettings(QVector<int> value);
  void setFanModeAdvanced(bool enabled);

  [[nodiscard]] bool isFanModeAdvancedEnabled() const;
  [[nodiscard]] int getCpuTemp() const;
  [[nodiscard]] int getGpuTemp() const;
  [[nodiscard]] int getFan1Rpm() const;
  [[nodiscard]] int getFan2Rpm() const;
  [[nodiscard]] int getFan1TargetSpeed() const;
  [[nodiscard]] int getFan2TargetSpeed() const;
  void tickCustomFanCurves(bool force = false);
  void restoreHardwareFanCurves() const;
  void setFanControlPaused(bool paused);

  [[nodiscard]] bool isUsbPowerShareSupport() const;
  [[nodiscard]] bool isWebCamOffSupport() const;
  [[nodiscard]] bool isChassisLightSupport() const;
  [[nodiscard]] bool getChassisLightState() const;
  void setChassisLightState(bool enabled) const;
  void restoreChassisLightState() const;
  [[nodiscard]] bool isShiftModeSupport() const;
  void setShiftMode(shift_mode mode) const;
  [[nodiscard]] bool isSuperBatterySupport() const;
  void setSuperBatteryState(bool enabled) const;

  [[nodiscard]] bool setCpuCoreOnline(int cpuIndex, bool online) const;
  [[nodiscard]] bool setCpuCoresMask(quint32 onlineMask) const;
  [[nodiscard]] quint32 getOnlineCpuMask() const;
  [[nodiscard]] bool getCpuCoreOnline(int cpuIndex) const;
  [[nodiscard]] bool setPowerLimits(int pl1Watts, int pl2Watts) const;
  [[nodiscard]] bool setCpuGovernor(const QString &governor,
                                    bool turbo = true) const;
  [[nodiscard]] bool setDgpuPciState(bool enable) const;
  [[nodiscard]] bool setDgpuPciStateAdvanced(bool enable, int powerLimitWatts,
                                             bool lockClocks) const;
  [[nodiscard]] bool getDgpuPciState() const;

  [[nodiscard]] HardwareProfile getHardwareProfile() const;
  void setHardwareProfile(HardwareProfile profile);

  [[nodiscard]] QString getEcFirmwareVersion() const;
  [[nodiscard]] QString getEcFirmwareReleaseDate() const;
  [[nodiscard]] bool isHelperConnected() const;
  [[nodiscard]] bool isHwmonAvailable() const;
  static QString hardwareProfileLabel(HardwareProfile profile);

  void loadSettings();
  void handleWakeEvent();

private:
  struct FanChannelState {
    double filteredTemp = -1.0;
    int appliedSpeed = -1;
    int lastWrittenSpeed = -1;
    int cooldownTicks = 0;
    int mismatchTicks = 0;
    bool forceAllSlots = false;
  };

  FanChannelState fan1State;
  FanChannelState fan2State;
  bool fanControlPaused = false;

  int detectFanModeAddress() const;
  void writeFanModeRaw(int modeValue) const;
  void applyStoredFanCurves();
  void applyProfileFanMode(HardwareProfile profile) const;
  void writeFanChannelTarget(int speedStartAddr, int tempStartAddr,
                             int rtSpeedAddr, int slotHintAddr, int targetSpeed,
                             const QVector<int> &storedSpeeds,
                             const QVector<int> &storedTemps,
                             FanChannelState &state) const;
};

#endif
