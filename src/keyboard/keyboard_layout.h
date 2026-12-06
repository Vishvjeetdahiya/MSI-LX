#ifndef KEYBOARD_LAYOUT_H
#define KEYBOARD_LAYOUT_H

#include <QColor>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

enum KeyGroupFlags {
    GroupNone      = 0,
    GroupFunction  = 1 << 0,
    GroupNumber    = 1 << 1,
    GroupAlpha     = 1 << 2,
    GroupWasd      = 1 << 3,
    GroupArrow     = 1 << 4,
    GroupModifier  = 1 << 5,
    GroupNav       = 1 << 6,
    GroupPower     = 1 << 7,
    GroupNumpad    = 1 << 8
};

struct KeyDefinition {
    QString id;
    QString label;
    QString secondaryLabel;
    int msiCode = 0;
    double unitWidth = 1.0;
    int groupFlags = GroupNone;
    int column = 0;
    int row = 0;
    double x = 0.0;
    double y = 0.0;
    double unitHeight = 1.0;
    bool hasHomingBar = false;
    bool hasLedDot = false;
};

struct MsiKeyCatalogEntry {
    QString category;
    QString displayName;
    QString defaultLabel;
    int msiCode = 0;
    double defaultWidth = 1.0;
    double defaultHeight = 1.0;
    int groupFlags = GroupNone;
};

struct KeyboardLayoutPreset {
    QString name;
    bool isBuiltIn = false;
    double snapGrid = 0.05;
    double keyGap = 0.10;
    QList<KeyDefinition> keys;
};

class KeyboardLayoutStore {
public:
    static QString defaultPresetName();
    static QStringList builtInPresetNames();
    static QList<KeyboardLayoutPreset> builtInPresets();
    static KeyboardLayoutPreset builtInPreset(const QString &name);

    static QVector<MsiKeyCatalogEntry> knownMsiKeyCatalog();
    static QString groupDisplayName(int groupFlags);
    static QString uniqueKeyId(const QString &baseName, int msiCode, const QList<KeyDefinition> &existingKeys);

    static QSet<QString> computeBorderKeyIds(const QList<KeyDefinition> &keys);

    static QJsonObject presetToJson(const KeyboardLayoutPreset &preset);
    static bool presetFromJson(const QJsonObject &obj, KeyboardLayoutPreset &outPreset, QString *errorOut = nullptr);

    static bool exportPresetToFile(const KeyboardLayoutPreset &preset, const QString &filePath, QString *errorOut = nullptr);
    static bool importPresetFromFile(const QString &filePath, KeyboardLayoutPreset &outPreset, QString *errorOut = nullptr);

    static QString activePresetName();
    static void setActivePresetName(const QString &name);

    static QStringList customPresetNames();
    static QList<KeyboardLayoutPreset> loadAllPresets();
    static KeyboardLayoutPreset loadPresetOrDefault(const QString &name);
    static bool saveCustomPreset(const KeyboardLayoutPreset &preset);
    static bool deleteCustomPreset(const QString &name);

    // Shared Per-Key color mode storage & resolution
    static const QStringList &builtInColorModeNames();
    static QStringList customColorModeNames();
    static void saveColorModeProfile(const QString &modeName, const QMap<int, QColor> &keyColors, bool registerCustom = false);
    static bool deleteCustomColorMode(const QString &modeName);
    static QMap<int, QColor> resolveColorMode(const QString &modeName, const QList<KeyDefinition> &keys);

    static QString activePerKeyEffectMode();
    static void setActivePerKeyEffectMode(const QString &modeName);
};

#endif
