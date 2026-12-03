#ifndef MSI_EC_H
#define MSI_EC_H

#include "service.h"

#include <QtCore/QObject>
#include <QtDBus/QDBusAbstractAdaptor>
#include <QtDBus/QDBusVariant>

class MsiEc : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", INTERFACE_NAME_MSI_EC)
public:
    explicit MsiEc(QObject *parent) : QDBusAbstractAdaptor(parent) {}

private:
    QString readFile(QString path) const;
    bool readFileOnOff(QString path) const;
    void writeFile(QString path, QString value) const;
    void writeFileOnOff(QString path, bool on) const;

public slots:
    [[nodiscard]] bool isMsiEcModuleLoaded() const;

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
    [[nodiscard]] QString getAvailableShiftModes() const;
    [[nodiscard]] QString getShiftMode() const;
    Q_NOREPLY void setShiftMode(QString mode) const;

    [[nodiscard]] bool hasSuperBattery() const;
    [[nodiscard]] bool getSuperBattery() const;
    Q_NOREPLY void setSuperBattery(bool enable) const;

    [[nodiscard]] bool hasFanMode() const;
    [[nodiscard]] QString getAvailableFanModes() const;
    [[nodiscard]] QString getFanMode() const;
    Q_NOREPLY void setFanMode(QString mode) const;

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
};

#endif
