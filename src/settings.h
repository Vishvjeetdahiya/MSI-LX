#ifndef MSI_LX_SETTINGS_H
#define MSI_LX_SETTINGS_H

#include <QString>
#include <QVariant>
#include <QVector>

class Settings {
public:
    QVariant getValue(const QString &key);
    QVector<int> getValueVector(const QString &key);
    static void setValue(const QString &key, const QVariant &value);
    static void setValue(const QString &key, const QVector<int> &value);
    bool isValueExist(const QString &key);
    static const char *storageName();
    static void migrateLegacySettings();
};

#endif
