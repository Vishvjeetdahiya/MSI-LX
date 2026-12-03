#ifndef MSI_EC_HELPER_H
#define MSI_EC_HELPER_H

#include "operate.h"
#include <QtCore/QObject>
#include <QtDBus/QDBusInterface>
#include <optional>

class MsiEcHelper : public QObject {
  Q_OBJECT
public:
  MsiEcHelper();

  [[nodiscard]] bool isMsiEcModuleLoaded();

  [[nodiscard]] bool hasWebcam() const;
  [[nodiscard]] bool getWebcam() const;
  Q_NOREPLY void setWebcam(bool enable) const;

  [[nodiscard]] bool hasWebcamBlock() const;
  [[nodiscard]] bool getWebcamBlock() const;
  Q_NOREPLY void setWebcamBlock(bool enable) const;

  [[nodiscard]] bool hasCoolerBoost() const;
  [[nodiscard]] bool getCoolerBoost() const;
  Q_NOREPLY void setCoolerBoost(bool enable) const;

  [[nodiscard]] bool hasShiftMode() const;
  [[nodiscard]] QList<shift_mode> getAvailableShiftModes() const;
  [[nodiscard]] shift_mode getShiftMode() const;
  Q_NOREPLY void setShiftMode(shift_mode mode) const;

  [[nodiscard]] bool hasSuperBattery() const;
  [[nodiscard]] bool getSuperBattery() const;
  Q_NOREPLY void setSuperBattery(bool enable) const;

  [[nodiscard]] bool hasFanMode() const;
  [[nodiscard]] QList<fan_mode> getAvailableFanModes() const;
  [[nodiscard]] fan_mode getFanMode() const;
  Q_NOREPLY void setFanMode(fan_mode mode) const;

  [[nodiscard]] QString getFWVersion() const;
  [[nodiscard]] QString getFWReleaseDate() const;

  [[nodiscard]] bool hasCPUBasicFanSpeed() const;
  [[nodiscard]] int getCPUBasicFanSpeed() const;
  Q_NOREPLY void setCPUBasicFanSpeed(int value) const;

  [[nodiscard]] bool hasBatteryStartThreshold() const;
  [[nodiscard]] int getBatteryStartThreshold() const;
  Q_NOREPLY void setBatteryStartThreshold(int value) const;

  [[nodiscard]] bool hasBatteryEndThreshold() const;
  [[nodiscard]] int getBatteryEndThreshold() const;
  Q_NOREPLY void setBatteryEndThreshold(int value) const;

  [[nodiscard]] bool hasBatteryCapacity() const;
  [[nodiscard]] int getBatteryCapacity() const;

  [[nodiscard]] bool hasBatteryStatus() const;
  [[nodiscard]] QString getBatteryStatus() const;

  [[nodiscard]] bool hasKeyboardBacklightBrightness() const;
  [[nodiscard]] int getKeyboardBacklightBrightness() const;
  Q_NOREPLY void setKeyboardBacklightBrightness(int value) const;

private:
  QDBusInterface *getIface() const;
  mutable QDBusInterface *iface = nullptr;
  void printError(QDBusError const &error) const;

  template <typename T>
  [[nodiscard]] std::optional<T> getOptionalValue(QString method) const;
  template <typename T>
  [[nodiscard]] T getValue(QString method, T defaultValue) const;
  template <typename T> Q_NOREPLY void setValue(QString method, T value) const;
};

#endif
