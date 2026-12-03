#include <QSettings>
#include <mutex>
#include <sstream>
#include "settings.h"

namespace {

const char kStorageName[] = "MSI-LX";
const char kLegacyStorageName[] = "MControlCenter";

QSettings &settingsStore() {
    static std::once_flag migratedFlag;
    std::call_once(migratedFlag, []() { Settings::migrateLegacySettings(); });
    static QSettings instance(kStorageName);
    return instance;
}

}

const char *Settings::storageName() {
    return kStorageName;
}

void Settings::migrateLegacySettings() {
    QSettings target(kStorageName);
    if (!target.allKeys().isEmpty())
        return;

    QSettings legacy(kLegacyStorageName);
    const QStringList keys = legacy.allKeys();
    if (keys.isEmpty())
        return;

    for (const QString &key : keys) {
        target.setValue(key, legacy.value(key));
    }
    target.sync();
}

QVariant Settings::getValue(const QString &key) {
    return settingsStore().value(key);
}

QVector<int> Settings::getValueVector(const QString &key) {
    QVector<int> value;
    std::stringstream string_stream(settingsStore().value(key).toString().toStdString());
    std::string item;
    while (std::getline(string_stream, item, '|')) {
        if (item.empty())
            continue;
        try {
            value.append(std::stoi(item));
        } catch (...) {
        }
    }
    return value;
}

void Settings::setValue(const QString &key, const QVariant &value) {
    QSettings &store = settingsStore();
    if (store.value(key) == value)
        return;
    store.setValue(key, value);
    store.sync();
}

void Settings::setValue(const QString &key, const QVector<int> &value) {
    QString resValue;
    for (int i = 0; i < value.size(); i++) {
        resValue.append(QString::number(value[i]));
        if (i < value.size() - 1)
            resValue.append("|");
    }
    QSettings &store = settingsStore();
    if (store.value(key) == resValue)
        return;
    store.setValue(key, resValue);
    store.sync();
}

bool Settings::isValueExist(const QString &key) {
    return settingsStore().contains(key);
}
