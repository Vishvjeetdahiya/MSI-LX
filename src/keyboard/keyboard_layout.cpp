#include "keyboard_layout.h"
#include "settings.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QSettings>
#include <QtMath>
#include <algorithm>

namespace {

const char kDefaultPresetName[] = "MSI Stealth-14-AI-Studio-A1VFG";

const char kSettingsActiveLayoutKey[] = "KeyboardStudio/ActiveLayoutPreset";
const char kSettingsCustomLayoutsKey[] = "KeyboardStudio/CustomLayouts";
const char kSettingsLayoutDataPrefix[] = "KeyboardStudio/LayoutData/";

const char kSettingsCustomModesKey[] = "KeyboardStudio/CustomModes";
const char kSettingsActiveModeKey[] = "KeyboardStudio/ActiveMode";
const char kSettingsProfileDataPrefix[] = "KeyboardStudio/ProfileData/";
const char kSettingsActivePerKeyEffectKey[] = "Keyboard/ActiveCustomMode";

KeyDefinition makeKey(const QString &id,
                      const QString &label,
                      int msiCode,
                      double x,
                      double y,
                      double width,
                      double height,
                      int groupFlags,
                      int col,
                      int row,
                      const QString &secondaryLabel = {},
                      bool hasHomingBar = false,
                      bool hasLedDot = false) {
    KeyDefinition def;
    def.id = id;
    def.label = label;
    def.secondaryLabel = secondaryLabel;
    def.msiCode = msiCode;
    def.x = x;
    def.y = y;
    def.unitWidth = width;
    def.unitHeight = height;
    def.groupFlags = groupFlags;
    def.column = col;
    def.row = row;
    def.hasHomingBar = hasHomingBar;
    def.hasLedDot = hasLedDot;
    return def;
}

void appendRowSpan(QList<KeyDefinition> &keys,
                   int rowIndex,
                   double y,
                   double totalWidth,
                   const QList<KeyDefinition> &rowKeys) {
    double sumWeights = 0.0;
    for (const auto &k : rowKeys) {
        sumWeights += k.unitWidth;
    }
    if (sumWeights <= 0.0) {
        return;
    }

    const double scale = totalWidth / sumWeights;
    double curX = 0.0;
    for (int col = 0; col < rowKeys.size(); ++col) {
        KeyDefinition def = rowKeys[col];
        def.x = curX;
        def.y = y;
        def.unitWidth = def.unitWidth * scale;
        if (def.unitHeight <= 0.0) {
            def.unitHeight = 1.0;
        }
        def.row = rowIndex;
        def.column = col;
        curX += def.unitWidth;
        keys.append(def);
    }
}

void appendExactRow(QList<KeyDefinition> &keys,
                    int rowIndex,
                    double y,
                    double startX,
                    const QList<KeyDefinition> &rowKeys) {
    double curX = startX;
    for (int col = 0; col < rowKeys.size(); ++col) {
        KeyDefinition def = rowKeys[col];
        def.x = curX;
        def.y = y;
        if (def.unitHeight <= 0.0) {
            def.unitHeight = 1.0;
        }
        def.row = rowIndex;
        def.column = col;
        curX += def.unitWidth;
        keys.append(def);
    }
}

KeyboardLayoutPreset makeStealth14A1VfgPreset() {
    KeyboardLayoutPreset preset;
    preset.name = kDefaultPresetName;
    preset.isBuiltIn = true;
    preset.snapGrid = 0.05;
    preset.keyGap = 0.14;

    // Row 0: 16 thin top keys spanning 14.50u cleanly (0.90625u wide x 0.65u tall)
    appendRowSpan(preset.keys, 0, 0.0, 14.50, {
        makeKey("esc",    "Esc",    41,  0, 0, 1.0, 0.65, GroupFunction, 0,  0, "", false, true),
        makeKey("f1",     "F1",     58,  0, 0, 1.0, 0.65, GroupFunction, 1,  0),
        makeKey("f2",     "F2",     59,  0, 0, 1.0, 0.65, GroupFunction, 2,  0),
        makeKey("f3",     "F3",     60,  0, 0, 1.0, 0.65, GroupFunction, 3,  0),
        makeKey("f4",     "F4",     61,  0, 0, 1.0, 0.65, GroupFunction, 4,  0),
        makeKey("f5",     "F5",     62,  0, 0, 1.0, 0.65, GroupFunction, 5,  0, "", false, true),
        makeKey("f6",     "F6",     63,  0, 0, 1.0, 0.65, GroupFunction, 6,  0),
        makeKey("f7",     "F7",     64,  0, 0, 1.0, 0.65, GroupFunction, 7,  0),
        makeKey("f8",     "F8",     65,  0, 0, 1.0, 0.65, GroupFunction, 8,  0),
        makeKey("f9",     "F9",     66,  0, 0, 1.0, 0.65, GroupFunction, 9,  0),
        makeKey("f10",    "F10",    67,  0, 0, 1.0, 0.65, GroupFunction, 10, 0),
        makeKey("f11",    "F11",    68,  0, 0, 1.0, 0.65, GroupFunction, 11, 0),
        makeKey("f12",    "F12",    69,  0, 0, 1.0, 0.65, GroupFunction, 12, 0),
        makeKey("prtscr", "PrtScr", 70,  0, 0, 1.0, 0.65, GroupNav,      13, 0),
        makeKey("del",    "Del",    76,  0, 0, 1.0, 0.65, GroupNav,      14, 0, "Ins"),
        makeKey("power",  "Power",  102, 0, 0, 1.0, 0.65, GroupPower,    15, 0, "", false, true),
    });

    // Row 1 (y = 0.65, sum = 0.75 + 12*1.00 + 1.75 = 14.50u)
    appendExactRow(preset.keys, 1, 0.65, 0.0, {
        makeKey("backtick",  "`",         53, 0, 0.65, 0.75, 1.0, GroupNumber,   0,  1, "~"),
        makeKey("1",         "1",         30, 0, 0.65, 1.00, 1.0, GroupNumber,   1,  1, "!"),
        makeKey("2",         "2",         31, 0, 0.65, 1.00, 1.0, GroupNumber,   2,  1, "@"),
        makeKey("3",         "3",         32, 0, 0.65, 1.00, 1.0, GroupNumber,   3,  1, "#"),
        makeKey("4",         "4",         33, 0, 0.65, 1.00, 1.0, GroupNumber,   4,  1, "$"),
        makeKey("5",         "5",         34, 0, 0.65, 1.00, 1.0, GroupNumber,   5,  1, "% / €"),
        makeKey("6",         "6",         35, 0, 0.65, 1.00, 1.0, GroupNumber,   6,  1, "^"),
        makeKey("7",         "7",         36, 0, 0.65, 1.00, 1.0, GroupNumber,   7,  1, "&"),
        makeKey("8",         "8",         37, 0, 0.65, 1.00, 1.0, GroupNumber,   8,  1, "*"),
        makeKey("9",         "9",         38, 0, 0.65, 1.00, 1.0, GroupNumber,   9,  1, "("),
        makeKey("0",         "0",         39, 0, 0.65, 1.00, 1.0, GroupNumber,   10, 1, ")"),
        makeKey("minus",     "-",         45, 0, 0.65, 1.00, 1.0, GroupNumber,   11, 1, "_"),
        makeKey("equal",     "=",         46, 0, 0.65, 1.00, 1.0, GroupNumber,   12, 1, "+"),
        makeKey("backspace", "Backspace", 42, 0, 0.65, 1.75, 1.0, GroupModifier, 13, 1),
    });

    // Row 2 (y = 1.65, sum = 1.25 + 12*1.00 + 1.25 = 14.50u)
    appendExactRow(preset.keys, 2, 1.65, 0.0, {
        makeKey("tab",       "Tab", 43, 0, 1.65, 1.25, 1.0, GroupModifier,          0,  2),
        makeKey("q",         "Q",   20, 0, 1.65, 1.00, 1.0, GroupAlpha,             1,  2),
        makeKey("w",         "W",   26, 0, 1.65, 1.00, 1.0, GroupAlpha | GroupWasd, 2,  2, "", true, false),
        makeKey("e",         "E",   8,  0, 1.65, 1.00, 1.0, GroupAlpha,             3,  2),
        makeKey("r",         "R",   21, 0, 1.65, 1.00, 1.0, GroupAlpha,             4,  2),
        makeKey("t",         "T",   23, 0, 1.65, 1.00, 1.0, GroupAlpha,             5,  2),
        makeKey("y",         "Y",   28, 0, 1.65, 1.00, 1.0, GroupAlpha,             6,  2),
        makeKey("u",         "U",   24, 0, 1.65, 1.00, 1.0, GroupAlpha,             7,  2),
        makeKey("i",         "I",   12, 0, 1.65, 1.00, 1.0, GroupAlpha,             8,  2),
        makeKey("o",         "O",   18, 0, 1.65, 1.00, 1.0, GroupAlpha,             9,  2),
        makeKey("p",         "P",   19, 0, 1.65, 1.00, 1.0, GroupAlpha,             10, 2),
        makeKey("lbracket",  "[",   47, 0, 1.65, 1.00, 1.0, GroupAlpha,             11, 2, "{"),
        makeKey("rbracket",  "]",   48, 0, 1.65, 1.00, 1.0, GroupAlpha,             12, 2, "}"),
        makeKey("backslash", "\\",  49, 0, 1.65, 1.25, 1.0, GroupAlpha,             13, 2, "|"),
    });

    // Row 3 (y = 2.65, sum = 1.50 + 11*1.00 + 2.00 = 14.50u)
    appendExactRow(preset.keys, 3, 2.65, 0.0, {
        makeKey("caps_lock",  "Caps Lock", 57, 0, 2.65, 1.50, 1.0, GroupModifier,          0,  3, "", false, true),
        makeKey("a",          "A",         4,  0, 2.65, 1.00, 1.0, GroupAlpha | GroupWasd, 1,  3),
        makeKey("s",          "S",         22, 0, 2.65, 1.00, 1.0, GroupAlpha | GroupWasd, 2,  3),
        makeKey("d",          "D",         7,  0, 2.65, 1.00, 1.0, GroupAlpha | GroupWasd, 3,  3),
        makeKey("f",          "F",         9,  0, 2.65, 1.00, 1.0, GroupAlpha,             4,  3, "", true, false),
        makeKey("g",          "G",         10, 0, 2.65, 1.00, 1.0, GroupAlpha,             5,  3),
        makeKey("h",          "H",         11, 0, 2.65, 1.00, 1.0, GroupAlpha,             6,  3),
        makeKey("j",          "J",         13, 0, 2.65, 1.00, 1.0, GroupAlpha,             7,  3, "", true, false),
        makeKey("k",          "K",         14, 0, 2.65, 1.00, 1.0, GroupAlpha,             8,  3),
        makeKey("l",          "L",         15, 0, 2.65, 1.00, 1.0, GroupAlpha,             9,  3),
        makeKey("semicolon",  ";",         51, 0, 2.65, 1.00, 1.0, GroupAlpha,             10, 3, ":"),
        makeKey("apostrophe", "'",         52, 0, 2.65, 1.00, 1.0, GroupAlpha,             11, 3, "\""),
        makeKey("enter",      "Enter",     40, 0, 2.65, 2.00, 1.0, GroupModifier,          12, 3),
    });

    // Row 4 (y = 3.65, sum = 2.00 + 10*1.00 + 2.50 = 14.50u)
    appendExactRow(preset.keys, 4, 3.65, 0.0, {
        makeKey("left_shift",  "Left Shift",  225, 0, 3.65, 2.00, 1.0, GroupModifier, 0,  4),
        makeKey("z",           "Z",           29,  0, 3.65, 1.00, 1.0, GroupAlpha,    1,  4),
        makeKey("x",           "X",           27,  0, 3.65, 1.00, 1.0, GroupAlpha,    2,  4),
        makeKey("c",           "C",           6,   0, 3.65, 1.00, 1.0, GroupAlpha,    3,  4),
        makeKey("v",           "V",           25,  0, 3.65, 1.00, 1.0, GroupAlpha,    4,  4),
        makeKey("b",           "B",           5,   0, 3.65, 1.00, 1.0, GroupAlpha,    5,  4),
        makeKey("n",           "N",           17,  0, 3.65, 1.00, 1.0, GroupAlpha,    6,  4),
        makeKey("m",           "M",           16,  0, 3.65, 1.00, 1.0, GroupAlpha,    7,  4),
        makeKey("comma",       ",",           54,  0, 3.65, 1.00, 1.0, GroupAlpha,    8,  4, "<"),
        makeKey("period",      ".",           55,  0, 3.65, 1.00, 1.0, GroupAlpha,    9,  4, ">"),
        makeKey("slash",       "/",           56,  0, 3.65, 1.00, 1.0, GroupAlpha,    10, 4, "?"),
        makeKey("right_shift", "Right Shift", 229, 0, 3.65, 2.50, 1.0, GroupModifier, 11, 4),
    });

    // Row 5 (y = 4.65, sum = 1.25+0.75+1.00+1.00+5.00+0.875+0.875+0.875 + (1.00+0.875+1.00) = 14.50u)
    appendExactRow(preset.keys, 5, 4.65, 0.0, {
        makeKey("ctrl",        "Ctrl",     224, 0, 4.65, 1.25,  1.0, GroupModifier, 0, 5),
        makeKey("fn",          "Fn",       240, 0, 4.65, 0.75,  1.0, GroupModifier, 1, 5),
        makeKey("windows",     "Windows",  227, 0, 4.65, 1.00,  1.0, GroupModifier, 2, 5),
        makeKey("alt",         "Alt",      226, 0, 4.65, 1.00,  1.0, GroupModifier, 3, 5),
        makeKey("spacebar",    "Spacebar", 44,  0, 4.65, 5.00,  1.0, GroupModifier, 4, 5),
        makeKey("altgr",       "AltGr",    230, 0, 4.65, 0.875, 1.0, GroupModifier, 5, 5),
        makeKey("backslash_2", "\\",       100, 0, 4.65, 0.875, 1.0, GroupAlpha,    6, 5, "|"),
        makeKey("copilot",     "Copilot",  228, 0, 4.65, 0.875, 1.0, GroupModifier, 7, 5),
    });

    // Bottom arrow cluster: 2 half-height sub-rows across [11.625 .. 14.50] (1.00 + 0.875 + 1.00)
    preset.keys.append(makeKey("pgup",        "PgUp",        75, 11.625, 4.65, 1.000, 0.50, GroupNav,   8,  5, "Home"));
    preset.keys.append(makeKey("up_arrow",    "Up arrow",    82, 12.625, 4.65, 0.875, 0.50, GroupArrow, 9,  5));
    preset.keys.append(makeKey("pgdn",        "PgDn",        78, 13.500, 4.65, 1.000, 0.50, GroupNav,   10, 5, "End"));
    preset.keys.append(makeKey("left_arrow",  "Left arrow",  80, 11.625, 5.15, 1.000, 0.50, GroupArrow, 11, 5));
    preset.keys.append(makeKey("down_arrow",  "Down arrow",  81, 12.625, 5.15, 0.875, 0.50, GroupArrow, 12, 5));
    preset.keys.append(makeKey("right_arrow", "Right arrow", 79, 13.500, 5.15, 1.000, 0.50, GroupArrow, 13, 5));

    return preset;
}

QColor computePresetColorForKey(const QString &modeName,
                                const KeyDefinition &key,
                                bool isBorder,
                                double maxRight) {
    Q_UNUSED(isBorder);
    const double centerX = key.x + key.unitWidth * 0.5;
    const double normX = std::clamp(centerX / std::max(1.0, maxRight), 0.0, 1.0);
    const double normY = std::clamp((key.y + key.unitHeight * 0.5) / 5.65, 0.0, 1.0);
    const bool inArrowCluster = (key.row == 5 && key.x >= 11.5);

    if (modeName.contains("Default Violet")) {
        return QColor("#F527C5");
    }
    if (modeName.contains("Fire & Magma")) {
        if (key.row == 0) return QColor("#FDE047");
        if (key.row == 1) return QColor("#F59E0B");
        if (key.row == 2) return QColor("#EA580C");
        if (key.row == 3) return QColor("#DC2626");
        if (key.row == 4) return QColor("#B91C1C");
        if (inArrowCluster) return (key.y < 5.0) ? QColor("#DC2626") : QColor("#EF4444");
        return QColor("#7F1D1D");
    }
    if (modeName.contains("Rainbow Wave")) {
        const int hue = static_cast<int>(normX * 336.0) % 360;
        return QColor::fromHsv(hue, 235, 255);
    }
    if (modeName.contains("Sunset Horizon Gradient")) {
        if (key.row == 5) {
            return (inArrowCluster && key.y < 5.0) ? QColor("#4338CA") : QColor("#1E1B4B");
        }
        const QColor horizonColors[5] = {
            QColor("#FDE047"), QColor("#F59E0B"), QColor("#EA580C"),
            QColor("#E11D48"), QColor("#7C3AED")
        };
        return horizonColors[std::clamp(key.row, 0, 4)];
    }
    if (modeName.contains("Ocean Abyss Gradient")) {
        if (key.row == 5) {
            return (inArrowCluster && key.y < 5.0) ? QColor("#1E40AF") : QColor("#0F172A");
        }
        const QColor oceanColors[5] = {
            QColor("#2DD4BF"), QColor("#38BDF8"), QColor("#0284C7"),
            QColor("#2563EB"), QColor("#1D4ED8")
        };
        return oceanColors[std::clamp(key.row, 0, 4)];
    }
    if (modeName.contains("Pastel Candy Dream")) {
        if (key.row == 0) return QColor("#86EFAC");
        if (key.row == 1 && key.id != "backspace") return QColor("#7DD3FC");
        if ((key.groupFlags & GroupWasd) || inArrowCluster) return QColor("#FDBA74");
        if ((key.groupFlags & GroupAlpha) && key.id != "backslash_2") return QColor("#F472B6");
        return QColor("#C084FC");
    }
    if (modeName.contains("Interstellar Cosmic Wave")) {
        if ((key.groupFlags & GroupWasd) || inArrowCluster) return QColor("#EC4899");
        if (key.id == "enter" || key.id == "spacebar" || key.id == "esc" ||
            key.id == "power" || key.id == "copilot") {
            return QColor("#06B6D4");
        }
        if (key.row == 0) return QColor("#6366F1");
        if (key.row == 1 && key.id != "backspace") return QColor("#8B5CF6");
        const double r = std::hypot((normX - 0.48) * 1.4, normY - 0.52);
        return (r < 0.42) ? QColor("#7C3AED") : QColor("#4C1D95");
    }
    return QColor("#F527C5");
}

} // namespace

QString KeyboardLayoutStore::defaultPresetName() {
    return QString::fromLatin1(kDefaultPresetName);
}

QStringList KeyboardLayoutStore::builtInPresetNames() {
    return {QString::fromLatin1(kDefaultPresetName)};
}

QList<KeyboardLayoutPreset> KeyboardLayoutStore::builtInPresets() {
    return {makeStealth14A1VfgPreset()};
}

KeyboardLayoutPreset KeyboardLayoutStore::builtInPreset(const QString &name) {
    Q_UNUSED(name);
    return makeStealth14A1VfgPreset();
}

QVector<MsiKeyCatalogEntry> KeyboardLayoutStore::knownMsiKeyCatalog() {
    QVector<MsiKeyCatalogEntry> entries;
    auto add = [&entries](const QString &cat, const QString &name, const QString &label,
                          int code, double w, double h, int grp) {
        entries.append({cat, name, label, code, w, h, grp});
    };

    add("Navigation", "Insert", "INS", 73, 1.0, 1.0, GroupNav);
    add("Navigation", "Home", "HOME", 74, 1.0, 1.0, GroupNav);
    add("Navigation", "End", "END", 77, 1.0, 1.0, GroupNav);
    add("Navigation", "Page Up", "PGUP", 75, 1.0, 1.0, GroupNav);
    add("Navigation", "Page Down", "PGDN", 78, 1.0, 1.0, GroupNav);
    add("Navigation", "Delete", "DEL", 76, 1.0, 1.0, GroupNav);
    add("Navigation", "Print Screen", "PRTSC", 70, 1.0, 1.0, GroupNav);
    add("Navigation", "Scroll Lock", "SCRLK", 71, 1.0, 1.0, GroupNav);
    add("Navigation", "Pause / Break", "PAUSE", 72, 1.0, 1.0, GroupNav);
    add("System", "Power Button", "PWR", 102, 1.0, 1.0, GroupPower);
    add("Modifiers", "Menu / Context App", "MENU", 101, 1.0, 1.0, GroupModifier);
    add("Modifiers", "Right Ctrl", "RCTRL", 228, 1.0, 1.0, GroupModifier);
    add("Modifiers", "Copilot Key", "COPILOT", 228, 1.0, 1.0, GroupModifier);
    add("Modifiers", "Fn Key", "FN", 240, 1.0, 1.0, GroupModifier);

    add("Numpad", "Num Lock", "NUMLK", 83, 1.0, 1.0, GroupNumpad);
    add("Numpad", "Numpad /", "NP /", 84, 1.0, 1.0, GroupNumpad);
    add("Numpad", "Numpad *", "NP *", 85, 1.0, 1.0, GroupNumpad);
    add("Numpad", "Numpad -", "NP -", 86, 1.0, 1.0, GroupNumpad);
    add("Numpad", "Numpad + (1u)", "NP +", 87, 1.0, 1.0, GroupNumpad);
    add("Numpad", "Numpad + (2u Tall)", "NP +", 87, 1.0, 2.0, GroupNumpad);
    add("Numpad", "Numpad Enter (1u)", "NP ENT", 88, 1.0, 1.0, GroupNumpad);
    add("Numpad", "Numpad Enter (2u Tall)", "NP ENT", 88, 1.0, 2.0, GroupNumpad);
    add("Numpad", "Numpad 0 (2u Wide)", "NP 0", 98, 2.0, 1.0, GroupNumpad);
    add("Numpad", "Numpad 0 (1u)", "NP 0", 98, 1.0, 1.0, GroupNumpad);
    add("Numpad", "Numpad 1", "NP 1", 89, 1.0, 1.0, GroupNumpad);
    add("Numpad", "Numpad 2", "NP 2", 90, 1.0, 1.0, GroupNumpad);
    add("Numpad", "Numpad 3", "NP 3", 91, 1.0, 1.0, GroupNumpad);
    add("Numpad", "Numpad 4", "NP 4", 92, 1.0, 1.0, GroupNumpad);
    add("Numpad", "Numpad 5", "NP 5", 93, 1.0, 1.0, GroupNumpad);
    add("Numpad", "Numpad 6", "NP 6", 94, 1.0, 1.0, GroupNumpad);
    add("Numpad", "Numpad 7", "NP 7", 95, 1.0, 1.0, GroupNumpad);
    add("Numpad", "Numpad 8", "NP 8", 96, 1.0, 1.0, GroupNumpad);
    add("Numpad", "Numpad 9", "NP 9", 97, 1.0, 1.0, GroupNumpad);
    add("Numpad", "Numpad .", "NP .", 99, 1.0, 1.0, GroupNumpad);

    add("ISO / Intl", "ISO 102nd (< > |)", "< > |", 100, 1.0, 1.0, GroupAlpha);
    add("ISO / Intl", "ISO Non-US # / ~", "# ~", 50, 1.0, 1.0, GroupAlpha);
    add("ISO / Intl", "JIS Ro / Underscore", "RO", 135, 1.0, 1.0, GroupAlpha);
    add("ISO / Intl", "JIS Katakana / Hiragana", "KANA", 136, 1.0, 1.0, GroupModifier);
    add("ISO / Intl", "JIS Yen", "YEN", 137, 1.0, 1.0, GroupAlpha);
    add("ISO / Intl", "JIS Henkan", "HENKAN", 138, 1.0, 1.0, GroupModifier);
    add("ISO / Intl", "JIS Muhenkan", "MUHENKAN", 139, 1.0, 1.0, GroupModifier);
    add("ISO / Intl", "Korean Hangul", "HANGUL", 144, 1.0, 1.0, GroupModifier);
    add("ISO / Intl", "Korean Hanja", "HANJA", 145, 1.0, 1.0, GroupModifier);

    const KeyboardLayoutPreset defPreset = makeStealth14A1VfgPreset();
    for (const KeyDefinition &k : defPreset.keys) {
        if (k.msiCode == 70 || k.msiCode == 75 || k.msiCode == 76 ||
            k.msiCode == 78 || k.msiCode == 100 || k.msiCode == 102 ||
            k.msiCode == 228 || k.msiCode == 240) {
            continue;
        }
        add("Standard", QString("%1 (Standard)").arg(k.label), k.label, k.msiCode, k.unitWidth, k.unitHeight, k.groupFlags);
    }
    return entries;
}

QString KeyboardLayoutStore::groupDisplayName(int groupFlags) {
    if (groupFlags & GroupNumpad) return QStringLiteral("Numpad");
    if (groupFlags & GroupPower) return QStringLiteral("Power");
    if (groupFlags & GroupNav) return QStringLiteral("Navigation");
    if (groupFlags & GroupArrow) return QStringLiteral("Arrow");
    if (groupFlags & GroupFunction) return QStringLiteral("Function");
    if (groupFlags & GroupNumber) return QStringLiteral("Number");
    if (groupFlags & GroupModifier) return QStringLiteral("Modifier");
    if (groupFlags & GroupWasd) return QStringLiteral("WASD");
    if (groupFlags & GroupAlpha) return QStringLiteral("Alpha");
    return QStringLiteral("Custom");
}

QString KeyboardLayoutStore::uniqueKeyId(const QString &baseName, int msiCode, const QList<KeyDefinition> &existingKeys) {
    QSet<QString> usedIds;
    for (const auto &k : existingKeys) {
        usedIds.insert(k.id);
    }

    QString slug = baseName.trimmed().toLower();
    slug.replace(QRegularExpression("[^a-z0-9]+"), "_");
    slug.remove(QRegularExpression("^_+|_+$"));
    if (slug.isEmpty()) {
        slug = QString("key_%1").arg(msiCode);
    }

    if (!usedIds.contains(slug)) {
        return slug;
    }

    int suffix = 2;
    while (usedIds.contains(QString("%1_%2").arg(slug).arg(suffix))) {
        ++suffix;
    }
    return QString("%1_%2").arg(slug).arg(suffix);
}

QSet<QString> KeyboardLayoutStore::computeBorderKeyIds(const QList<KeyDefinition> &keys) {
    QSet<QString> borderIds;
    if (keys.isEmpty()) {
        return borderIds;
    }

    double minY = keys.first().y;
    double maxBottom = 0.0;
    QMap<int, double> rowMinX;
    QMap<int, double> rowMaxRight;

    for (const auto &k : keys) {
        minY = std::min(minY, k.y);
        maxBottom = std::max(maxBottom, k.y + k.unitHeight);
        const int r = qRound(k.y);
        const double right = k.x + k.unitWidth;
        if (!rowMinX.contains(r)) {
            rowMinX[r] = k.x;
            rowMaxRight[r] = right;
        } else {
            rowMinX[r] = std::min(rowMinX[r], k.x);
            rowMaxRight[r] = std::max(rowMaxRight[r], right);
        }
    }

    for (const auto &k : keys) {
        const int r = qRound(k.y);
        const double right = k.x + k.unitWidth;
        const double bottom = k.y + k.unitHeight;
        if (k.y <= minY + 0.15 ||
            bottom >= maxBottom - 0.15 ||
            k.x <= rowMinX.value(r) + 0.15 ||
            right >= rowMaxRight.value(r) - 0.15) {
            borderIds.insert(k.id);
        }
    }
    return borderIds;
}

QJsonObject KeyboardLayoutStore::presetToJson(const KeyboardLayoutPreset &preset) {
    QJsonObject root;
    root.insert("version", 1);
    root.insert("name", preset.name);
    root.insert("snapGrid", preset.snapGrid);
    root.insert("keyGap", preset.keyGap);

    QJsonArray arr;
    for (const auto &k : preset.keys) {
        QJsonObject obj;
        obj.insert("id", k.id);
        obj.insert("label", k.label);
        if (!k.secondaryLabel.isEmpty()) obj.insert("secondaryLabel", k.secondaryLabel);
        obj.insert("msiCode", k.msiCode);
        obj.insert("x", k.x);
        obj.insert("y", k.y);
        obj.insert("w", k.unitWidth);
        obj.insert("h", k.unitHeight);
        obj.insert("row", k.row);
        obj.insert("col", k.column);
        obj.insert("group", k.groupFlags);
        if (k.hasHomingBar) obj.insert("hasHomingBar", true);
        if (k.hasLedDot) obj.insert("hasLedDot", true);
        arr.append(obj);
    }
    root.insert("keys", arr);
    return root;
}

bool KeyboardLayoutStore::presetFromJson(const QJsonObject &obj, KeyboardLayoutPreset &outPreset, QString *errorOut) {
    if (!obj.contains("keys") || !obj.value("keys").isArray()) {
        if (errorOut) *errorOut = QStringLiteral("Missing 'keys' array in layout preset.");
        return false;
    }

    KeyboardLayoutPreset parsed;
    parsed.name = obj.value("name").toString().trimmed();
    parsed.isBuiltIn = false;
    parsed.snapGrid = std::clamp(obj.value("snapGrid").toDouble(0.05), 0.01, 1.0);
    parsed.keyGap = std::clamp(obj.value("keyGap").toDouble(0.10), 0.0, 0.50);

    const QJsonArray arr = obj.value("keys").toArray();
    for (const QJsonValue &val : arr) {
        if (!val.isObject()) continue;
        const QJsonObject ko = val.toObject();
        KeyDefinition k;
        k.msiCode = std::clamp(ko.value("msiCode").toInt(-1), 0, 255);
        k.label = ko.value("label").toString().trimmed();
        if (k.label.isEmpty()) {
            k.label = QString("KEY %1").arg(k.msiCode);
        }
        k.secondaryLabel = ko.value("secondaryLabel").toString().trimmed();
        k.hasHomingBar = ko.value("hasHomingBar").toBool(false);
        k.hasLedDot = ko.value("hasLedDot").toBool(false);
        k.x = std::max(0.0, ko.value("x").toDouble(0.0));
        k.y = std::max(0.0, ko.value("y").toDouble(0.0));
        k.unitWidth = std::max(0.01, ko.value("w").toDouble(1.0));
        k.unitHeight = std::max(0.01, ko.value("h").toDouble(1.0));
        k.row = ko.contains("row") ? ko.value("row").toInt() : qRound(k.y);
        k.column = ko.contains("col") ? ko.value("col").toInt() : qRound(k.x);
        k.groupFlags = ko.value("group").toInt(GroupNone);

        const QString rawId = ko.value("id").toString().trimmed();
        k.id = uniqueKeyId(rawId.isEmpty() ? k.label : rawId, k.msiCode, parsed.keys);
        parsed.keys.append(k);
    }

    if (parsed.keys.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("Layout preset contains no valid keys.");
        return false;
    }

    outPreset = parsed;
    return true;
}

bool KeyboardLayoutStore::exportPresetToFile(const KeyboardLayoutPreset &preset, const QString &filePath, QString *errorOut) {
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorOut) *errorOut = file.errorString();
        return false;
    }

    const QJsonDocument doc(presetToJson(preset));
    if (file.write(doc.toJson(QJsonDocument::Indented)) == -1) {
        if (errorOut) *errorOut = file.errorString();
        return false;
    }
    return true;
}

bool KeyboardLayoutStore::importPresetFromFile(const QString &filePath, KeyboardLayoutPreset &outPreset, QString *errorOut) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorOut) *errorOut = file.errorString();
        return false;
    }

    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        if (errorOut) *errorOut = parseErr.errorString();
        return false;
    }

    return presetFromJson(doc.object(), outPreset, errorOut);
}

QString KeyboardLayoutStore::activePresetName() {
    QSettings s(Settings::storageName());
    return s.value(kSettingsActiveLayoutKey, defaultPresetName()).toString();
}

void KeyboardLayoutStore::setActivePresetName(const QString &name) {
    QSettings s(Settings::storageName());
    s.setValue(kSettingsActiveLayoutKey, name);
    s.sync();
}

QStringList KeyboardLayoutStore::customPresetNames() {
    QSettings s(Settings::storageName());
    return s.value(kSettingsCustomLayoutsKey).toStringList();
}

QList<KeyboardLayoutPreset> KeyboardLayoutStore::loadAllPresets() {
    QList<KeyboardLayoutPreset> list = builtInPresets();
    QSettings s(Settings::storageName());
    const QStringList names = s.value(kSettingsCustomLayoutsKey).toStringList();
    for (const QString &name : names) {
        if (builtInPresetNames().contains(name)) continue;
        const QString jsonStr = s.value(QString("%1%2").arg(kSettingsLayoutDataPrefix, name)).toString();
        if (jsonStr.isEmpty()) continue;
        const QJsonDocument doc = QJsonDocument::fromJson(jsonStr.toUtf8());
        KeyboardLayoutPreset preset;
        if (doc.isObject() && presetFromJson(doc.object(), preset)) {
            preset.name = name;
            preset.isBuiltIn = false;
            list.append(preset);
        }
    }
    return list;
}

KeyboardLayoutPreset KeyboardLayoutStore::loadPresetOrDefault(const QString &name) {
    for (const auto &preset : loadAllPresets()) {
        if (preset.name == name) {
            return preset;
        }
    }
    return makeStealth14A1VfgPreset();
}

bool KeyboardLayoutStore::saveCustomPreset(const KeyboardLayoutPreset &preset) {
    const QString trimmed = preset.name.trimmed();
    if (trimmed.isEmpty() || builtInPresetNames().contains(trimmed) || preset.keys.isEmpty()) {
        return false;
    }

    KeyboardLayoutPreset toSave = preset;
    toSave.name = trimmed;
    toSave.isBuiltIn = false;

    QSettings s(Settings::storageName());
    QStringList names = s.value(kSettingsCustomLayoutsKey).toStringList();
    if (!names.contains(trimmed)) {
        names.append(trimmed);
        s.setValue(kSettingsCustomLayoutsKey, names);
    }

    const QString jsonStr = QString::fromUtf8(QJsonDocument(presetToJson(toSave)).toJson(QJsonDocument::Compact));
    s.setValue(QString("%1%2").arg(kSettingsLayoutDataPrefix, trimmed), jsonStr);
    s.sync();
    return true;
}

bool KeyboardLayoutStore::deleteCustomPreset(const QString &name) {
    if (builtInPresetNames().contains(name)) {
        return false;
    }
    QSettings s(Settings::storageName());
    QStringList names = s.value(kSettingsCustomLayoutsKey).toStringList();
    if (!names.removeAll(name)) {
        s.remove(QString("%1%2").arg(kSettingsLayoutDataPrefix, name));
        s.sync();
        return false;
    }
    s.setValue(kSettingsCustomLayoutsKey, names);
    s.remove(QString("%1%2").arg(kSettingsLayoutDataPrefix, name));
    if (s.value(kSettingsActiveLayoutKey).toString() == name) {
        s.setValue(kSettingsActiveLayoutKey, defaultPresetName());
    }
    s.sync();
    return true;
}

const QStringList &KeyboardLayoutStore::builtInColorModeNames() {
    static const QStringList kNames = {
        "Default Violet",
        "Fire & Magma",
        "Rainbow Wave",
        "Sunset Horizon Gradient",
        "Ocean Abyss Gradient",
        "Pastel Candy Dream",
        "Interstellar Cosmic Wave"
    };
    return kNames;
}

QStringList KeyboardLayoutStore::customColorModeNames() {
    QSettings s(Settings::storageName());
    return s.value(kSettingsCustomModesKey).toStringList();
}

void KeyboardLayoutStore::saveColorModeProfile(const QString &modeName,
                                               const QMap<int, QColor> &keyColors,
                                               bool registerCustom) {
    const QString trimmed = modeName.trimmed();
    if (trimmed.isEmpty()) return;

    QJsonObject obj;
    for (auto it = keyColors.constBegin(); it != keyColors.constEnd(); ++it) {
        obj.insert(QString::number(it.key()), it.value().name(QColor::HexRgb).toUpper());
    }
    const QString jsonStr = QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact));

    QSettings s(Settings::storageName());
    if (!builtInColorModeNames().contains(trimmed)) {
        if (registerCustom) {
            QStringList customModes = s.value(kSettingsCustomModesKey).toStringList();
            if (!customModes.contains(trimmed)) {
                customModes.append(trimmed);
                s.setValue(kSettingsCustomModesKey, customModes);
            }
        }
        s.setValue(QString("%1%2").arg(kSettingsProfileDataPrefix, trimmed), jsonStr);
    }
    s.setValue(kSettingsActiveModeKey, trimmed);
    s.sync();
}

bool KeyboardLayoutStore::deleteCustomColorMode(const QString &modeName) {
    if (builtInColorModeNames().contains(modeName)) {
        return false;
    }
    QSettings s(Settings::storageName());
    QStringList customModes = s.value(kSettingsCustomModesKey).toStringList();
    const int removed = customModes.removeAll(modeName);
    s.setValue(kSettingsCustomModesKey, customModes);
    s.remove(QString("%1%2").arg(kSettingsProfileDataPrefix, modeName));
    if (s.value(kSettingsActivePerKeyEffectKey).toString() == modeName) {
        s.remove(kSettingsActivePerKeyEffectKey);
    }
    s.sync();
    return removed > 0;
}

QMap<int, QColor> KeyboardLayoutStore::resolveColorMode(const QString &modeName,
                                                        const QList<KeyDefinition> &keys) {
    QMap<int, QColor> result;
    if (!builtInColorModeNames().contains(modeName)) {
        QSettings s(Settings::storageName());
        const QString jsonStr = s.value(QString("%1%2").arg(kSettingsProfileDataPrefix, modeName)).toString();
        if (!jsonStr.isEmpty()) {
            const QJsonDocument doc = QJsonDocument::fromJson(jsonStr.toUtf8());
            if (doc.isObject()) {
                const QJsonObject obj = doc.object();
                for (const auto &k : keys) {
                    const QString keyStr = QString::number(k.msiCode);
                    result.insert(k.msiCode, obj.contains(keyStr) ? QColor(obj.value(keyStr).toString()) : QColor("#F527C5"));
                }
                for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
                    bool ok = false;
                    const int code = it.key().toInt(&ok);
                    if (ok && !result.contains(code)) {
                        result.insert(code, QColor(it.value().toString()));
                    }
                }
                return result;
            }
        }
    }

    const QSet<QString> borderIds = computeBorderKeyIds(keys);
    double maxRight = 15.0;
    for (const auto &k : keys) {
        maxRight = std::max(maxRight, k.x + k.unitWidth);
    }

    for (const auto &k : keys) {
        result.insert(k.msiCode, computePresetColorForKey(modeName, k, borderIds.contains(k.id), maxRight));
    }
    return result;
}

QString KeyboardLayoutStore::activePerKeyEffectMode() {
    QSettings s(Settings::storageName());
    return s.value(kSettingsActivePerKeyEffectKey).toString().trimmed();
}

void KeyboardLayoutStore::setActivePerKeyEffectMode(const QString &modeName) {
    QSettings s(Settings::storageName());
    const QString trimmed = modeName.trimmed();
    if (trimmed.isEmpty()) {
        s.remove(kSettingsActivePerKeyEffectKey);
    } else {
        s.setValue(kSettingsActivePerKeyEffectKey, trimmed);
    }
    s.sync();
}
