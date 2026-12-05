#include "thememanager.h"

#include <QApplication>
#include <QColor>
#include <QPalette>
#include <QProxyStyle>
#include <QStyle>
#include <QStyleFactory>
#include <mutex>

namespace {

std::once_flag s_captureFlag;
QString s_defaultStyleName;
QPalette s_defaultPalette;
AppTheme s_currentTheme = AppTheme::System;
bool s_customThemeApplied = false;

struct ThemeSpec {
    const char *window;
    const char *base;
    const char *altBase;
    const char *button;
    const char *text;
    const char *disabled;
    const char *highlight;
    const char *light;
    const char *midlight;
    const char *mid;
    const char *dark;
    const char *shadow;
    const char *link;
    const char *menuBg;
    const char *menuBorder;
    const char *accentBg;
    const char *accentHoverBg;
    const char *accentPressedBg;
    const char *accentBorder;
};

constexpr ThemeSpec kDarkSpec{
    "#1E2024", // window
    "#16181B", // base
    "#25282E", // altBase
    "#2B2E35", // button
    "#ECEFF4", // text
    "#7D8490", // disabled
    "#3B82F6", // highlight
    "#3B3F48", // light
    "#32363E", // midlight
    "#3E434D", // mid
    "#121417", // dark
    "#0B0C0E", // shadow
    "#60A5FA", // link
    "#25282E", // menuBg
    "#3E434D", // menuBorder
    "#2B3340", // accentBg
    "#344054", // accentHoverBg
    "#212936", // accentPressedBg
    "#3B82F6"  // accentBorder
};

constexpr ThemeSpec kLightSpec{
    "#F4F5F7", // window
    "#FFFFFF", // base
    "#EBEEF2", // altBase
    "#E6E8EC", // button
    "#1C1E21", // text
    "#8C939D", // disabled
    "#2563EB", // highlight
    "#FFFFFF", // light
    "#EFF1F4", // midlight
    "#C4C9D2", // mid
    "#9DA4B0", // dark
    "#707782", // shadow
    "#2563EB", // link
    "#FFFFFF", // menuBg
    "#C4C9D2", // menuBorder
    "#EBF2FE", // accentBg
    "#DBEAFE", // accentHoverBg
    "#BFDBFE", // accentPressedBg
    "#2563EB"  // accentBorder
};

QPalette buildPalette(const ThemeSpec &spec) {
    QPalette pal;
    const QColor window(spec.window);
    const QColor base(spec.base);
    const QColor altBase(spec.altBase);
    const QColor button(spec.button);
    const QColor text(spec.text);
    const QColor disabled(spec.disabled);
    const QColor highlight(spec.highlight);

    pal.setColor(QPalette::Window, window);
    pal.setColor(QPalette::WindowText, text);
    pal.setColor(QPalette::Base, base);
    pal.setColor(QPalette::AlternateBase, altBase);
    pal.setColor(QPalette::ToolTipBase, QColor(spec.menuBg));
    pal.setColor(QPalette::ToolTipText, text);
    pal.setColor(QPalette::Text, text);
    pal.setColor(QPalette::PlaceholderText, disabled);
    pal.setColor(QPalette::Button, button);
    pal.setColor(QPalette::ButtonText, text);
    pal.setColor(QPalette::BrightText, QColor("#FFFFFF"));
    pal.setColor(QPalette::Light, QColor(spec.light));
    pal.setColor(QPalette::Midlight, QColor(spec.midlight));
    pal.setColor(QPalette::Mid, QColor(spec.mid));
    pal.setColor(QPalette::Dark, QColor(spec.dark));
    pal.setColor(QPalette::Shadow, QColor(spec.shadow));
    pal.setColor(QPalette::Link, QColor(spec.link));
    pal.setColor(QPalette::Highlight, highlight);
    pal.setColor(QPalette::HighlightedText, QColor("#FFFFFF"));

    pal.setColor(QPalette::Disabled, QPalette::WindowText, disabled);
    pal.setColor(QPalette::Disabled, QPalette::Text, disabled);
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, disabled);
    pal.setColor(QPalette::Disabled, QPalette::Highlight, QColor(spec.mid));
    pal.setColor(QPalette::Disabled, QPalette::HighlightedText, disabled);

    return pal;
}

QString buildStyleSheet(const ThemeSpec &spec) {
    return QStringLiteral(
        "QToolTip { background-color: %1; color: %2; border: 1px solid %3; padding: 4px 6px; border-radius: 4px; }"
        "QMenu { background-color: %1; color: %2; border: 1px solid %3; padding: 4px; }"
        "QMenu::item { padding: 5px 20px; border-radius: 4px; }"
        "QMenu::item:selected { background-color: %4; color: #FFFFFF; }"
        "QMenu::item:disabled { color: %11; background-color: transparent; }"
        "QMenu::separator { height: 1px; background: %3; margin: 4px 8px; }"
        "QGroupBox { border: 1px solid %3; border-radius: 6px; margin-top: 10px; padding-top: 10px; font-weight: bold; }"
        "QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px; background-color: %5; }"
        "QPushButton#perKeyStudioButton, QPushButton#keyboardApplyButton {"
        "  background-color: %6; border: 1px solid %9; border-radius: 4px;"
        "  padding: 6px 16px; font-weight: bold; color: %2;"
        "}"
        "QPushButton#perKeyStudioButton:hover, QPushButton#keyboardApplyButton:hover {"
        "  background-color: %7; border-color: %4;"
        "}"
        "QPushButton#perKeyStudioButton:pressed, QPushButton#keyboardApplyButton:pressed {"
        "  background-color: %8; border-color: %4;"
        "}"
        "QPushButton#perKeyStudioButton:disabled, QPushButton#keyboardApplyButton:disabled {"
        "  background-color: %10; border-color: %3; color: %11;"
        "}"
    ).arg(QLatin1StringView(spec.menuBg),
          QLatin1StringView(spec.text),
          QLatin1StringView(spec.menuBorder),
          QLatin1StringView(spec.highlight),
          QLatin1StringView(spec.window),
          QLatin1StringView(spec.accentBg),
          QLatin1StringView(spec.accentHoverBg),
          QLatin1StringView(spec.accentPressedBg),
          QLatin1StringView(spec.accentBorder),
          QLatin1StringView(spec.button),
          QLatin1StringView(spec.disabled));
}

void applySpecTheme(const ThemeSpec &spec) {
    qApp->setStyleSheet(QString());
    if (QStyle *fusion = QStyleFactory::create(QStringLiteral("Fusion"))) {
        qApp->setStyle(fusion);
    }
    qApp->setPalette(buildPalette(spec));
    qApp->setStyleSheet(buildStyleSheet(spec));
}

} // namespace

void ThemeManager::captureSystemDefaults() {
    if (!qApp) {
        return;
    }
    std::call_once(s_captureFlag, []() {
        QStyle *style = QApplication::style();
        const QStringList knownStyles = QStyleFactory::keys();
        while (style && (style->objectName().isEmpty()
                         || !knownStyles.contains(style->objectName(), Qt::CaseInsensitive))) {
            auto *proxy = qobject_cast<QProxyStyle *>(style);
            if (!proxy || !proxy->baseStyle() || proxy->baseStyle() == style) {
                break;
            }
            style = proxy->baseStyle();
        }
        if (style) {
            s_defaultStyleName = style->objectName();
        }
        s_defaultPalette = QApplication::palette();
    });
}

void ThemeManager::applyTheme(AppTheme theme) {
    if (!qApp) {
        return;
    }
    captureSystemDefaults();

    if (theme == AppTheme::Dark) {
        applySpecTheme(kDarkSpec);
        s_customThemeApplied = true;
    } else if (theme == AppTheme::Light) {
        applySpecTheme(kLightSpec);
        s_customThemeApplied = true;
    } else {
        if (!qApp->styleSheet().isEmpty()) {
            qApp->setStyleSheet(QString());
        }
        if (s_customThemeApplied) {
            if (!s_defaultStyleName.isEmpty()) {
                if (QStyle *style = QStyleFactory::create(s_defaultStyleName)) {
                    qApp->setStyle(style);
                }
            }
            qApp->setPalette(s_defaultPalette);
            s_customThemeApplied = false;
        }
    }

    s_currentTheme = theme;
}

AppTheme ThemeManager::currentTheme() {
    return s_currentTheme;
}

AppTheme ThemeManager::fromString(const QString &value) {
    const QString normalized = value.trimmed().toLower();
    if (normalized == QLatin1String("dark")) {
        return AppTheme::Dark;
    }
    if (normalized == QLatin1String("light")) {
        return AppTheme::Light;
    }
    return AppTheme::System;
}

QString ThemeManager::toString(AppTheme theme) {
    switch (theme) {
    case AppTheme::Dark:
        return QStringLiteral("dark");
    case AppTheme::Light:
        return QStringLiteral("light");
    case AppTheme::System:
    default:
        return QStringLiteral("system");
    }
}

bool ThemeManager::isDarkActive() {
    if (!qApp) {
        return false;
    }
    return qApp->palette().color(QPalette::Window).lightness() < 128;
}
