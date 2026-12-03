#include "msi-ec.h"
#include <QFile>

const QString msi_ec_path = "/sys/devices/platform/msi-ec";
const QString msi_ec_webcam = msi_ec_path + "/webcam";
const QString msi_ec_webcam_block = msi_ec_path + "/webcam_block";
const QString msi_ec_cooler_boost = msi_ec_path + "/cooler_boost";
const QString msi_ec_available_shift_modes = msi_ec_path + "/available_shift_modes";
const QString msi_ec_shift_mode = msi_ec_path + "/shift_mode";
const QString msi_ec_super_battery = msi_ec_path + "/super_battery";
const QString msi_ec_available_fan_modes = msi_ec_path + "/available_fan_modes";
const QString msi_ec_fan_mode = msi_ec_path + "/fan_mode";
const QString msi_ec_fw_version = msi_ec_path + "/fw_version";
const QString msi_ec_fw_release_date = msi_ec_path + "/fw_release_date";
const QString msi_ec_cpu_basic_fan_speed = msi_ec_path + "/cpu/basic_fan_speed";
const QString msi_ec_bat1 = "/sys/class/power_supply/BAT1";
const QString msi_ec_bat1_start_threshold = msi_ec_bat1 + "/charge_control_start_threshold";
const QString msi_ec_bat1_end_threshold = msi_ec_bat1 + "/charge_control_end_threshold";
const QString msi_ec_bat1_capacity = msi_ec_bat1 + "/capacity";
const QString msi_ec_bat1_status = msi_ec_bat1 + "/status";
const QString msi_ec_kbd_backlight_brightness = "/sys/class/leds/msiacpi::kbd_backlight/brightness";

QString MsiEc::readFile(QString path) const {
    if (QFile file(path); file.exists() && file.open(QIODevice::ReadOnly)) {
        return file.readAll().chopped(1);
    }
    return "";
}

bool MsiEc::readFileOnOff(QString path) const {
    return readFile(path) == "on";
}

void MsiEc::writeFile(QString path, QString value) const {
    if (QFile file(path); file.exists() && file.open(QIODevice::WriteOnly)) {
        file.write(value.toUtf8());
    }
}

void MsiEc::writeFileOnOff(QString path, bool on) const {
    writeFile(path, on ? "on" : "off");
}

bool MsiEc::isMsiEcModuleLoaded() const {
    if (QFile::exists(msi_ec_fw_version)) {
        return true;
    }
    fprintf(stderr, "%s\n", qPrintable("The msi_ec kernel module is not loaded"));
    return false;
}

bool MsiEc::hasWebcam() const {
    return QFile::exists(msi_ec_webcam);
}
bool MsiEc::getWebcam() const {
    return readFileOnOff(msi_ec_webcam);
}
void MsiEc::setWebcam(bool enable) const {
    writeFileOnOff(msi_ec_webcam, enable);
}

bool MsiEc::hasWebcamBlock() const {
    return QFile::exists(msi_ec_webcam_block);
}
bool MsiEc::getWebcamBlock() const {
    return readFileOnOff(msi_ec_webcam_block);
}
void MsiEc::setWebcamBlock(bool enable) const {
    writeFileOnOff(msi_ec_webcam_block, enable);
}

bool MsiEc::hasCoolerBoost() const {
    return QFile::exists(msi_ec_cooler_boost);
}
bool MsiEc::getCoolerBoost() const {
    return readFileOnOff(msi_ec_cooler_boost);
}
void MsiEc::setCoolerBoost(bool enable) const {
    writeFileOnOff(msi_ec_cooler_boost, enable);
}

bool MsiEc::hasShiftMode() const {
    return QFile::exists(msi_ec_shift_mode);
}
QString MsiEc::getAvailableShiftModes() const {
    return readFile(msi_ec_available_shift_modes);
}
QString MsiEc::getShiftMode() const {
    return readFile(msi_ec_shift_mode);
}
void MsiEc::setShiftMode(QString mode) const {
    writeFile(msi_ec_shift_mode, mode);
}

bool MsiEc::hasSuperBattery() const {
    return QFile::exists(msi_ec_super_battery);
}
bool MsiEc::getSuperBattery() const {
    return readFileOnOff(msi_ec_super_battery);
}
void MsiEc::setSuperBattery(bool enable) const {
    writeFileOnOff(msi_ec_super_battery, enable);
}

bool MsiEc::hasFanMode() const {
    return QFile::exists(msi_ec_fan_mode);
}
QString MsiEc::getAvailableFanModes() const {
    return readFile(msi_ec_available_fan_modes);
}
QString MsiEc::getFanMode() const {
    return readFile(msi_ec_fan_mode);
}
void MsiEc::setFanMode(QString mode) const {
    writeFile(msi_ec_fan_mode, mode);
}

QString MsiEc::getFWVersion() const {
    return readFile(msi_ec_fw_version);
}

QString MsiEc::getFWReleaseDate() const {
    return readFile(msi_ec_fw_release_date);
}

bool MsiEc::hasCPUBasicFanSpeed() const {
    return QFile::exists(msi_ec_cpu_basic_fan_speed);
}
int MsiEc::getCPUBasicFanSpeed() const {
    return readFile(msi_ec_cpu_basic_fan_speed).toInt();
}
void MsiEc::setCPUBasicFanSpeed(int value) const {
    writeFile(msi_ec_cpu_basic_fan_speed, QString::number(value));
}

bool MsiEc::hasBatteryStartThreshold() const {
    return QFile::exists(msi_ec_bat1_start_threshold);
}
int MsiEc::getBatteryStartThreshold() const {
    return readFile(msi_ec_bat1_start_threshold).toInt();
}
void MsiEc::setBatteryStartThreshold(int value) const {
    writeFile(msi_ec_bat1_start_threshold, QString::number(value));
}

bool MsiEc::hasBatteryEndThreshold() const {
    return QFile::exists(msi_ec_bat1_end_threshold);
}
int MsiEc::getBatteryEndThreshold() const {
    return readFile(msi_ec_bat1_end_threshold).toInt();
}
void MsiEc::setBatteryEndThreshold(int value) const {
    writeFile(msi_ec_bat1_end_threshold, QString::number(value));
}

bool MsiEc::hasBatteryCapacity() const {
    return QFile::exists(msi_ec_bat1_capacity);
}
int MsiEc::getBatteryCapacity() const {
    return readFile(msi_ec_bat1_capacity).toInt();
}

bool MsiEc::hasBatteryStatus() const {
    return QFile::exists(msi_ec_bat1_status);
}
QString MsiEc::getBatteryStatus() const {
    return readFile(msi_ec_bat1_status);
}

bool MsiEc::hasKeyboardBacklightBrightness() const {
    return QFile::exists(msi_ec_kbd_backlight_brightness);
}
int MsiEc::getKeyboardBacklightBrightness() const {
    return readFile(msi_ec_kbd_backlight_brightness).toInt();
}
void MsiEc::setKeyboardBacklightBrightness(int value) const {
    writeFile(msi_ec_kbd_backlight_brightness, QString::number(value));
}
