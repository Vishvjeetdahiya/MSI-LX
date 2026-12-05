#ifndef MSI_LX_THEMEMANAGER_H
#define MSI_LX_THEMEMANAGER_H

#include <QString>

enum class AppTheme {
    System = 0,
    Dark = 1,
    Light = 2
};

class ThemeManager {
public:
    static void captureSystemDefaults();
    static void applyTheme(AppTheme theme);
    static AppTheme currentTheme();
    static AppTheme fromString(const QString &value);
    static QString toString(AppTheme theme);
    static bool isDarkActive();
};

#endif
