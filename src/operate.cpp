#include "operate.h"
#include "fancurvewidget.h"
#include "helper.h"
#include "msi-ec_helper.h"
#include "settings.h"
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDir>
#include <QFile>
#include <algorithm>
#include <cmath>

Helper helper;
MsiEcHelper msiEcHelper;

const int usbPowerShareAddress = 0xBF;
const int usbPowerShareOff = 0x08;
const int usbPowerShareOn = 0x28;

const int coolerBoostAddress = 0x98;

const int stealthLedAddress = 0x2C;
const int stealthLedBitMask = 0x10;

const int cpuTempAddress = 0x68;
const int fan1RtSpeedAddress = 0x71;
const int fan1SpeedSettingStartAddress = 0x72;
const int fan1TempSettingStartAddress = 0x6A;
const int fan1SlotHintAddress = 0xFD;
const int fan1TachHighAddress = 0xC8;

const int gpuTempAddress = 0x80;
const int fan2RtSpeedAddress = 0x89;
const int fan2SpeedSettingStartAddress = 0x8A;
const int fan2TempSettingStartAddress = 0x82;
const int fan2SlotHintAddress = 0xFE;
const int fan2TachHighAddress = 0xCA;

const int fanSpeedSettingsCount = 7;
const int fanTempSettingsCount = fanSpeedSettingsCount - 1;

int fanModeAddress;
const int fanModeAddress_0xD4 = 0xD4;
const int fanModeAddress_0xF4 = 0xF4;
const int fanModeAuto = 0x0D;
const int fanModeSilent = 0x1D;
const int fanModeBasic = 0x4D;
const int fanModeAdvanced = 0x8D;

const QString settingsGroup = "Settings/";

namespace {

QVector<int> sanitizeSpeedCurve(const QVector<int> &values) {
  QVector<int> out;
  out.reserve(values.size());
  for (int v : values)
    out.push_back(std::clamp(v, 0, 150));
  return out;
}

QVector<int> sanitizeTempCurve(const QVector<int> &values) {
  QVector<int> out;
  out.reserve(values.size());
  int prev = 0;
  for (int v : values) {
    int minAllowed = std::min(100, prev + 1);
    int clamped = std::clamp(v, minAllowed, 100);
    out.push_back(clamped);
    prev = clamped;
  }
  return out;
}

QVector<int> readEcVector(int startAddr, int count) {
  QVector<int> out;
  out.reserve(count);
  for (int i = 0; i < count; ++i)
    out.push_back(helper.getValue(startAddr + i));
  return out;
}

QVector<int> readCurveSetting(const QString &key, int startAddr, int count,
                              bool isTemp) {
  Settings s;
  if (s.isValueExist(settingsGroup + key)) {
    QVector<int> stored = s.getValueVector(settingsGroup + key);
    if (stored.size() == count)
      return isTemp ? sanitizeTempCurve(stored) : sanitizeSpeedCurve(stored);
  }
  QVector<int> raw = readEcVector(startAddr, count);
  bool valid = (raw.size() == count);
  for (int v : raw) {
    if (v < 0)
      valid = false;
  }
  if (!valid)
    return raw;
  return isTemp ? sanitizeTempCurve(raw) : sanitizeSpeedCurve(raw);
}

void writeEcTable(int startAddr, const QVector<int> &values) {
  for (int i = 0; i < values.size(); ++i)
    helper.putValue(startAddr + i, values[i]);
}

void ensureCurveSettingSeeded(const QString &key, int startAddr, int count,
                              bool isTemp) {
  Settings s;
  if (s.isValueExist(settingsGroup + key) &&
      s.getValueVector(settingsGroup + key).size() == count) {
    return;
  }
  QVector<int> raw = readEcVector(startAddr, count);
  if (raw.size() != count)
    return;
  for (int v : raw) {
    if (v < 0)
      return;
  }
  Settings::setValue(settingsGroup + key,
                     isTemp ? sanitizeTempCurve(raw) : sanitizeSpeedCurve(raw));
}

void ensureAllCurveSettingsSeeded() {
  ensureCurveSettingSeeded("fan1SpeedSettings", fan1SpeedSettingStartAddress,
                           fanSpeedSettingsCount, false);
  ensureCurveSettingSeeded("fan1TempSettings", fan1TempSettingStartAddress,
                           fanTempSettingsCount, true);
  ensureCurveSettingSeeded("fan2SpeedSettings", fan2SpeedSettingStartAddress,
                           fanSpeedSettingsCount, false);
  ensureCurveSettingSeeded("fan2TempSettings", fan2TempSettingStartAddress,
                           fanTempSettingsCount, true);
}

QString findMsiWmiHwmonPath() {
  static QString cachedPath;
  if (!cachedPath.isEmpty() && QFile::exists(cachedPath + "/fan1_input"))
    return cachedPath;

  QDir dir("/sys/class/hwmon");
  const QStringList entries =
      dir.entryList(QStringList() << "hwmon*", QDir::Dirs);
  for (const QString &entry : entries) {
    QString candidate = "/sys/class/hwmon/" + entry;
    QFile nameFile(candidate + "/name");
    if (nameFile.open(QIODevice::ReadOnly)) {
      if (QString::fromUtf8(nameFile.readAll()).trimmed() ==
          "msi_wmi_platform") {
        cachedPath = candidate;
        return cachedPath;
      }
    }
  }
  return QString();
}

int readFanRpmSensor(const QString &hwmonLeaf, int ecTachHighAddr) {
  QString hwmonPath = findMsiWmiHwmonPath();
  if (!hwmonPath.isEmpty()) {
    QFile f(hwmonPath + "/" + hwmonLeaf);
    if (f.open(QIODevice::ReadOnly)) {
      bool ok = false;
      int rpm = QString::fromUtf8(f.readAll()).trimmed().toInt(&ok);
      if (ok && rpm >= 0)
        return rpm;
    }
  }
  int hi = helper.getValue(ecTachHighAddr);
  int lo = helper.getValue(ecTachHighAddr + 1);
  if (hi < 0 || lo < 0)
    return -1;
  int tach = (hi << 8) | lo;
  return tach > 0 ? (480000 / tach) : 0;
}

int evaluateFilteredTarget(int rawTemp, const QVector<int> &speeds,
                           const QVector<int> &temps, bool force,
                           double &filteredTemp, int &appliedSpeed,
                           int &cooldownTicks) {
  if (speeds.size() != fanSpeedSettingsCount ||
      temps.size() != fanTempSettingsCount)
    return -1;

  double tNow = static_cast<double>(std::clamp(rawTemp, 0, 100));
  if (force || filteredTemp < 0.0) {
    filteredTemp = tNow;
    cooldownTicks = 0;
  } else if (tNow >= filteredTemp) {
    filteredTemp = tNow;
    cooldownTicks = 0;
  } else {
    double drop = filteredTemp - tNow;
    if (drop >= 2.0) {
      filteredTemp = std::max(tNow, filteredTemp - std::max(0.6, drop * 0.40));
      cooldownTicks = 0;
    } else {
      if (++cooldownTicks >= 4) {
        filteredTemp = tNow;
        cooldownTicks = 0;
      }
    }
  }

  int targetSpeed = FanCurveWidget::evaluateCurve(speeds, temps, filteredTemp);
  targetSpeed = std::clamp(targetSpeed, 0, 150);

  int curvePeak = *std::max_element(speeds.begin(), speeds.end());
  bool zeroTransition = (appliedSpeed == 0) != (targetSpeed == 0);
  bool atExtreme = (targetSpeed == 0 || targetSpeed >= curvePeak);
  if (force || appliedSpeed < 0 || zeroTransition || atExtreme ||
      std::abs(targetSpeed - appliedSpeed) >= 2) {
    appliedSpeed = targetSpeed;
  }
  return appliedSpeed;
}

}

Operate::Operate() = default;

void Operate::closeHelperApp() const { helper.quit(); }

bool Operate::isEcSysModuleLoaded() const {
  if (QFile::exists("/sys/kernel/debug/ec/ec0/io") || QFile::exists("/dev/ec"))
    return true;
  return helper.isEcSysModuleLoaded();
}

bool Operate::isMsiEcLoaded() const {
  if (QFile::exists("/sys/devices/platform/msi-ec"))
    return true;
  return msiEcHelper.isMsiEcModuleLoaded();
}

bool Operate::loadEcSysModule() const { return helper.loadEcSysModule(); }

bool Operate::updateEcData() const { return helper.updateData(); }

void Operate::updateEcDataAsync() const { helper.updateDataAsync(); }

bool Operate::doProbe() const {
  fanModeAddress = detectFanModeAddress();
  return true;
}

bool Operate::isFan2Support() const {
  if (isMsiEcLoaded())
    return QFile::exists("/sys/devices/platform/msi-ec/gpu");
  return helper.getOptionalValue(fan2SpeedSettingStartAddress).has_value();
}

QVector<int> Operate::getFan1SpeedSettings() const {
  return readCurveSetting("fan1SpeedSettings", fan1SpeedSettingStartAddress,
                          fanSpeedSettingsCount, false);
}

QVector<int> Operate::getFan2SpeedSettings() const {
  return readCurveSetting("fan2SpeedSettings", fan2SpeedSettingStartAddress,
                          fanSpeedSettingsCount, false);
}

QVector<int> Operate::getFan1TempSettings() const {
  return readCurveSetting("fan1TempSettings", fan1TempSettingStartAddress,
                          fanTempSettingsCount, true);
}

QVector<int> Operate::getFan2TempSettings() const {
  return readCurveSetting("fan2TempSettings", fan2TempSettingStartAddress,
                          fanTempSettingsCount, true);
}

bool Operate::getUsbPowerShareState() const {
  return helper.getValue(usbPowerShareAddress) == usbPowerShareOn;
}

bool Operate::getWebCamState() const {
  if (msiEcHelper.hasWebcam())
    return msiEcHelper.getWebcam();
  return false;
}

bool Operate::getCoolerBoostState() const {
  if (msiEcHelper.hasCoolerBoost())
    return msiEcHelper.getCoolerBoost();
  return helper.getValue(coolerBoostAddress) > 127;
}

fan_mode Operate::getFanMode() const {
  if (msiEcHelper.hasFanMode())
    return msiEcHelper.getFanMode();
  switch (helper.getValue(fanModeAddress)) {
  case fanModeAuto:
    return fan_mode::auto_fan_mode;
  case fanModeSilent:
    return fan_mode::silent_fan_mode;
  case fanModeBasic:
    return fan_mode::basic_fan_mode;
  case fanModeAdvanced:
    return fan_mode::advanced_fan_mode;
  default:
    return fan_mode::unknown_fan_mode;
  }
}

void Operate::setUsbPowerShareState(bool enabled) const {
  int value = enabled ? usbPowerShareOn : usbPowerShareOff;
  helper.putValue(usbPowerShareAddress, value);
  Settings::setValue(settingsGroup + "UsbPowerShare", enabled);
}

void Operate::setWebCamState(bool enabled) const {
  if (msiEcHelper.hasWebcam())
    msiEcHelper.setWebcam(enabled);
}

void Operate::setCoolerBoostState(bool enabled) const {
  if (msiEcHelper.hasCoolerBoost())
    return msiEcHelper.setCoolerBoost(enabled);
  int value = helper.getValue(coolerBoostAddress);
  if (enabled && (value < 128))
    helper.putValue(coolerBoostAddress, value + 128);
  if (!enabled && (value > 127))
    helper.putValue(coolerBoostAddress, value - 128);
}

void Operate::setFan1SpeedSettings(QVector<int> value) {
  if (value.size() != fanSpeedSettingsCount)
    return;
  QVector<int> sanitized = sanitizeSpeedCurve(value);
  Settings::setValue(settingsGroup + QString("fan1SpeedSettings"), sanitized);
  fan1State = FanChannelState{};
  if (!isFanModeAdvancedEnabled())
    writeEcTable(fan1SpeedSettingStartAddress, sanitized);
}

void Operate::setFan2SpeedSettings(QVector<int> value) {
  if (value.size() != fanSpeedSettingsCount)
    return;
  QVector<int> sanitized = sanitizeSpeedCurve(value);
  Settings::setValue(settingsGroup + QString("fan2SpeedSettings"), sanitized);
  fan2State = FanChannelState{};
  if (!isFanModeAdvancedEnabled())
    writeEcTable(fan2SpeedSettingStartAddress, sanitized);
}

void Operate::setFan1TempSettings(QVector<int> value) {
  if (value.size() != fanTempSettingsCount)
    return;
  QVector<int> sanitized = sanitizeTempCurve(value);
  Settings::setValue(settingsGroup + QString("fan1TempSettings"), sanitized);
  writeEcTable(fan1TempSettingStartAddress, sanitized);
  fan1State = FanChannelState{};
}

void Operate::setFan2TempSettings(QVector<int> value) {
  if (value.size() != fanTempSettingsCount)
    return;
  QVector<int> sanitized = sanitizeTempCurve(value);
  Settings::setValue(settingsGroup + QString("fan2TempSettings"), sanitized);
  writeEcTable(fan2TempSettingStartAddress, sanitized);
  fan2State = FanChannelState{};
}

void Operate::setFanModeAdvanced(bool enabled) {
  Settings::setValue(settingsGroup + "fanModeAdvanced", enabled);
  fan1State = FanChannelState{};
  fan2State = FanChannelState{};
  if (enabled) {
    (void)helper.updateData();
    ensureAllCurveSettingsSeeded();
    writeFanModeRaw(fanModeAdvanced);
    tickCustomFanCurves(true);
  } else {
    restoreHardwareFanCurves();
    applyProfileFanMode(getHardwareProfile());
  }
}

int Operate::getCpuTemp() const { return helper.getValue(cpuTempAddress); }

int Operate::getGpuTemp() const { return helper.getValue(gpuTempAddress); }

int Operate::getFan1Rpm() const {
  return readFanRpmSensor("fan1_input", fan1TachHighAddress);
}

int Operate::getFan2Rpm() const {
  return readFanRpmSensor("fan2_input", fan2TachHighAddress);
}

int Operate::getFan1TargetSpeed() const {
  if (isFanModeAdvancedEnabled() && !getCoolerBoostState() &&
      fan1State.appliedSpeed >= 0) {
    return fan1State.appliedSpeed;
  }
  return helper.getValue(fan1RtSpeedAddress);
}

int Operate::getFan2TargetSpeed() const {
  if (isFanModeAdvancedEnabled() && !getCoolerBoostState() &&
      fan2State.appliedSpeed >= 0) {
    return fan2State.appliedSpeed;
  }
  return helper.getValue(fan2RtSpeedAddress);
}

void Operate::setFanControlPaused(bool paused) {
  fanControlPaused = paused;
  if (!paused) {
    fan1State = FanChannelState{};
    fan2State = FanChannelState{};
  }
}

void Operate::restoreHardwareFanCurves() const {
  if (!isEcSysModuleLoaded())
    return;
  (void)helper.updateData();
  writeEcTable(fan1TempSettingStartAddress, getFan1TempSettings());
  writeEcTable(fan1SpeedSettingStartAddress, getFan1SpeedSettings());
  if (isFan2Support()) {
    writeEcTable(fan2TempSettingStartAddress, getFan2TempSettings());
    writeEcTable(fan2SpeedSettingStartAddress, getFan2SpeedSettings());
  }
}

void Operate::tickCustomFanCurves(bool force) {
  if (fanControlPaused || !isFanModeAdvancedEnabled())
    return;
  if (!isEcSysModuleLoaded() || getCoolerBoostState())
    return;

  if (force)
    (void)helper.updateData();

  if (helper.getValue(fanModeAddress) != fanModeAdvanced)
    helper.putValue(fanModeAddress, fanModeAdvanced);

  auto applyChannel = [this, force](int temp, const QVector<int> &speeds,
                                    const QVector<int> &temps, int speedStart,
                                    int tempStart, int rtSpeed, int slotHint,
                                    FanChannelState &state) {
    if (temp < 0 || temp > 125)
      return;
    int target =
        evaluateFilteredTarget(temp, speeds, temps, force, state.filteredTemp,
                               state.appliedSpeed, state.cooldownTicks);
    if (target >= 0) {
      writeFanChannelTarget(speedStart, tempStart, rtSpeed, slotHint, target,
                            speeds, temps, state);
    }
  };

  applyChannel(getCpuTemp(), getFan1SpeedSettings(), getFan1TempSettings(),
               fan1SpeedSettingStartAddress, fan1TempSettingStartAddress,
               fan1RtSpeedAddress, fan1SlotHintAddress, fan1State);

  if (isFan2Support()) {
    applyChannel(getGpuTemp(), getFan2SpeedSettings(), getFan2TempSettings(),
                 fan2SpeedSettingStartAddress, fan2TempSettingStartAddress,
                 fan2RtSpeedAddress, fan2SlotHintAddress, fan2State);
  }
}

void Operate::writeFanChannelTarget(int speedStartAddr, int tempStartAddr,
                                    int rtSpeedAddr, int slotHintAddr,
                                    int targetSpeed,
                                    const QVector<int> &storedSpeeds,
                                    const QVector<int> &storedTemps,
                                    FanChannelState &state) const {
  if (storedSpeeds.size() != fanSpeedSettingsCount ||
      storedTemps.size() != fanTempSettingsCount) {
    return;
  }

  writeEcTable(tempStartAddr, storedTemps);

  int currentRt = helper.getValue(rtSpeedAddr);
  bool possibleSlotMismatch =
      (state.lastWrittenSpeed >= 0 && currentRt > state.lastWrittenSpeed &&
       (currentRt == storedSpeeds[5] || currentRt == storedSpeeds[6]));
  if (possibleSlotMismatch) {
    if (++state.mismatchTicks >= 3)
      state.forceAllSlots = true;
  } else {
    state.mismatchTicks = 0;
  }

  int slotHint = helper.getValue(slotHintAddr);
  for (int i = 0; i < fanSpeedSettingsCount; ++i) {
    int slotValue = targetSpeed;
    if (i >= 5 && !state.forceAllSlots && slotHint != i) {
      slotValue = std::clamp(std::max(targetSpeed, storedSpeeds[i]), 0, 150);
    }
    helper.putValue(speedStartAddr + i, slotValue);
  }
  state.lastWrittenSpeed = targetSpeed;
}

bool Operate::isUsbPowerShareSupport() const {
  return (helper.getValue(usbPowerShareAddress) == usbPowerShareOff ||
          helper.getValue(usbPowerShareAddress) == usbPowerShareOn);
}

bool Operate::isWebCamOffSupport() const {
  return msiEcHelper.hasWebcamBlock();
}

bool Operate::isChassisLightSupport() const { return isEcSysModuleLoaded(); }

bool Operate::getChassisLightState() const {
  if (auto val = helper.getOptionalValue(stealthLedAddress); val.has_value()) {
    return (val.value() & stealthLedBitMask) != 0;
  }
  Settings s;
  return s.isValueExist(settingsGroup + "ChassisLight")
             ? s.getValue(settingsGroup + "ChassisLight").toBool()
             : true;
}

void Operate::setChassisLightState(bool enabled) const {
  Settings::setValue(settingsGroup + "ChassisLight", enabled);
  if (enabled) {
    bool clearedEcLock = false;
    if (msiEcHelper.hasShiftMode() &&
        msiEcHelper.getShiftMode() == shift_mode::eco_mode) {
      msiEcHelper.setShiftMode(shift_mode::comfort_mode);
      clearedEcLock = true;
    }
    if (msiEcHelper.hasSuperBattery() && msiEcHelper.getSuperBattery()) {
      msiEcHelper.setSuperBattery(false);
      clearedEcLock = true;
    }
    if (clearedEcLock &&
        getHardwareProfile() == HardwareProfile::BatterySaver) {
      (void)setPowerLimits(15, 25);
    }
  }
  if (isEcSysModuleLoaded()) {
    helper.updateData();
    if (auto val = helper.getOptionalValue(stealthLedAddress);
        val.has_value()) {
      int next = enabled ? (val.value() | stealthLedBitMask)
                         : (val.value() & ~stealthLedBitMask);
      if (next != val.value()) {
        helper.putValue(stealthLedAddress, next);
      }
    }
  }
}

void Operate::restoreChassisLightState() const {
  if (!isChassisLightSupport())
    return;
  Settings s;
  bool lightEnabled = s.isValueExist(settingsGroup + "ChassisLight")
                          ? s.getValue(settingsGroup + "ChassisLight").toBool()
                          : true;
  setChassisLightState(lightEnabled);
}

bool Operate::isShiftModeSupport() const { return msiEcHelper.hasShiftMode(); }

void Operate::setShiftMode(shift_mode mode) const {
  if (msiEcHelper.hasShiftMode()) {
    msiEcHelper.setShiftMode(mode);
  }
}

bool Operate::isSuperBatterySupport() const {
  return msiEcHelper.hasSuperBattery();
}

void Operate::setSuperBatteryState(bool enabled) const {
  Settings::setValue(settingsGroup + "SuperBattery", enabled);
  if (msiEcHelper.hasSuperBattery()) {
    msiEcHelper.setSuperBattery(enabled);
  }
}

bool Operate::setCpuCoreOnline(int cpuIndex, bool online) const {
  return helper.setCpuCoreOnline(cpuIndex, online);
}

bool Operate::setCpuCoresMask(quint32 onlineMask) const {
  if (!helper.setCpuCoresMask(onlineMask)) {
    for (int i = 1; i <= 21; ++i) {
      bool shouldBeOnline = (onlineMask & (1U << i)) != 0;
      if (getCpuCoreOnline(i) != shouldBeOnline) {
        (void)helper.setCpuCoreOnline(i, shouldBeOnline);
      }
    }
  }
  return true;
}

quint32 Operate::getOnlineCpuMask() const {
  QFile file("/sys/devices/system/cpu/online");
  if (!file.open(QIODevice::ReadOnly))
    return 0x3FFFFF;
  QString content = QString::fromUtf8(file.readAll()).trimmed();
  file.close();

  quint32 mask = 0;
  const QStringList parts = content.split(',', Qt::SkipEmptyParts);
  for (const QString &part : parts) {
    if (part.contains('-')) {
      const QStringList range = part.split('-');
      if (range.size() == 2) {
        int start = range[0].toInt();
        int end = range[1].toInt();
        for (int c = start; c <= end && c < 32; ++c) {
          mask |= (1U << c);
        }
      }
    } else {
      int c = part.toInt();
      if (c >= 0 && c < 32)
        mask |= (1U << c);
    }
  }
  return mask;
}

bool Operate::getCpuCoreOnline(int cpuIndex) const {
  if (cpuIndex == 0)
    return true;
  if (cpuIndex < 0 || cpuIndex > 21)
    return false;
  QFile file(QString("/sys/devices/system/cpu/cpu%1/online").arg(cpuIndex));
  if (file.open(QIODevice::ReadOnly)) {
    QByteArray content = file.readAll().trimmed();
    file.close();
    return content == "1";
  }
  return QFile::exists(QString("/sys/devices/system/cpu/cpu%1").arg(cpuIndex));
}

bool Operate::setPowerLimits(int pl1Watts, int pl2Watts) const {
  return helper.setPowerLimits(pl1Watts, pl2Watts);
}

bool Operate::setCpuGovernor(const QString &governor, bool turbo) const {
  return helper.setCpuGovernor(governor, turbo);
}

bool Operate::setDgpuPciState(bool enable) const {
  return helper.setDgpuPciState(enable);
}

bool Operate::setDgpuPciStateAdvanced(bool enable, int powerLimitWatts,
                                      bool lockClocks) const {
  return helper.setDgpuPciStateAdvanced(enable, powerLimitWatts, lockClocks);
}

bool Operate::getDgpuPciState() const { return helper.getDgpuPciState(); }

HardwareProfile Operate::getHardwareProfile() const {
  Settings s;
  if (s.isValueExist(settingsGroup + "HardwareProfile")) {
    int val = s.getValue(settingsGroup + "HardwareProfile").toInt();
    if (val >= 0 && val <= 3)
      return static_cast<HardwareProfile>(val);
  }
  return HardwareProfile::Balanced;
}

void Operate::setHardwareProfile(HardwareProfile profile) {
  Settings::setValue(settingsGroup + "HardwareProfile",
                     static_cast<int>(profile));
  bool advancedFans = isFanModeAdvancedEnabled();

  if (msiEcHelper.hasShiftMode()) {
    if (profile == HardwareProfile::Performance ||
        profile == HardwareProfile::AIMode) {
      msiEcHelper.setShiftMode(shift_mode::turbo_mode);
    } else {
      msiEcHelper.setShiftMode(shift_mode::comfort_mode);
    }
  }
  if (msiEcHelper.hasSuperBattery()) {
    msiEcHelper.setSuperBattery(false);
  }

  switch (profile) {
  case HardwareProfile::BatterySaver:
    (void)setPowerLimits(15, 25);
    (void)setCpuCoresMask(0x30F001);
    (void)setDgpuPciState(false);
    (void)setCpuGovernor("powersave", false);
    break;

  case HardwareProfile::Balanced:
    (void)setPowerLimits(28, 45);
    (void)setCpuCoresMask(0x3FF021);
    (void)setDgpuPciStateAdvanced(true, 40, false);
    (void)setCpuGovernor("balance_power", true);
    break;

  case HardwareProfile::Performance:
    (void)setPowerLimits(110, 160);
    (void)setCpuCoresMask(0x3FFFFF);
    (void)setDgpuPciStateAdvanced(true, 90, false);
    (void)setCpuGovernor("performance", true);
    break;

  case HardwareProfile::AIMode:
    (void)setPowerLimits(110, 160);
    (void)setCpuCoresMask(0x3FFFFF);
    (void)setDgpuPciStateAdvanced(true, 90, true);
    (void)setCpuGovernor("performance", true);
    break;
  }

  if (advancedFans) {
    applyStoredFanCurves();
  } else {
    applyProfileFanMode(profile);
  }

  restoreChassisLightState();
}

void Operate::loadSettings() {
  Settings s;

  if (s.isValueExist(settingsGroup + "HardwareProfile"))
    setHardwareProfile(getHardwareProfile());

  restoreChassisLightState();

  if (isUsbPowerShareSupport() &&
      s.isValueExist(settingsGroup + "UsbPowerShare"))
    setUsbPowerShareState(s.getValue(settingsGroup + "UsbPowerShare").toBool());

  if (isFanModeAdvancedEnabled()) {
    applyStoredFanCurves();
  } else {
    restoreHardwareFanCurves();
    applyProfileFanMode(getHardwareProfile());
  }
}

void Operate::handleWakeEvent() {
  setFanControlPaused(false);
  if (isFanModeAdvancedEnabled()) {
    applyStoredFanCurves();
  } else {
    applyProfileFanMode(getHardwareProfile());
  }
}

bool Operate::isFanModeAdvancedEnabled() const {
  Settings s;
  return s.isValueExist(settingsGroup + "fanModeAdvanced") &&
         s.getValue(settingsGroup + "fanModeAdvanced").toBool();
}

void Operate::writeFanModeRaw(int modeValue) const {
  (void)helper.updateData();
  helper.putValue(fanModeAddress, modeValue);
}

void Operate::applyStoredFanCurves() {
  (void)helper.updateData();
  ensureAllCurveSettingsSeeded();

  fan1State = FanChannelState{};
  fan2State = FanChannelState{};

  if (isFanModeAdvancedEnabled()) {
    writeFanModeRaw(fanModeAdvanced);
    tickCustomFanCurves(true);
  } else {
    restoreHardwareFanCurves();
  }
}

void Operate::applyProfileFanMode(HardwareProfile profile) const {
  if (profile == HardwareProfile::BatterySaver) {
    writeFanModeRaw(fanModeSilent);
  } else {
    writeFanModeRaw(fanModeAuto);
  }
}

int Operate::detectFanModeAddress() const {
  if (int fanModeValue = helper.getValue(fanModeAddress_0xD4);
      fanModeValue == fanModeAuto || fanModeValue == fanModeSilent ||
      fanModeValue == fanModeBasic || fanModeValue == fanModeAdvanced)
    return fanModeAddress_0xD4;
  return fanModeAddress_0xF4;
}

QString Operate::getEcFirmwareVersion() const {
  if (!isMsiEcLoaded()) {
    return {};
  }
  return msiEcHelper.getFWVersion();
}

QString Operate::getEcFirmwareReleaseDate() const {
  if (!isMsiEcLoaded()) {
    return {};
  }
  return msiEcHelper.getFWReleaseDate();
}

bool Operate::isHelperConnected() const {
  const auto *busIface = QDBusConnection::systemBus().interface();
  if (busIface &&
      busIface->isServiceRegistered(QStringLiteral("org.msilx.Helper"))) {
    return true;
  }
  return helper.isEcSysModuleLoaded();
}

bool Operate::isHwmonAvailable() const {
  if (QDir(QStringLiteral("/sys/devices/platform/msi_wmi_platform")).exists()) {
    return true;
  }
  const QDir hwmonDir(QStringLiteral("/sys/class/hwmon"));
  const QStringList entries =
      hwmonDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
  for (const QString &entry : entries) {
    QFile nameFile(hwmonDir.filePath(entry + QStringLiteral("/name")));
    if (nameFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
      if (QString::fromUtf8(nameFile.readAll()).trimmed() ==
          QStringLiteral("msi_wmi_platform")) {
        return true;
      }
    }
  }
  return false;
}

QString Operate::hardwareProfileLabel(HardwareProfile profile) {
  switch (profile) {
  case HardwareProfile::BatterySaver:
    return QStringLiteral("Battery Saver");
  case HardwareProfile::Balanced:
    return QStringLiteral("Balanced");
  case HardwareProfile::Performance:
    return QStringLiteral("Performance");
  case HardwareProfile::AIMode:
    return QStringLiteral("AI Mode");
  }
  return QStringLiteral("Balanced");
}
