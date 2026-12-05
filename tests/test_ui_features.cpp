#include <QAction>
#include <QApplication>
#include <QImage>
#include <QLabel>
#include <QMenu>
#include <QPalette>
#include <QPixmap>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStyle>
#include <QtTest>

#include <algorithm>

#include "keyboard/perkeystudiodialog.h"
#include "thememanager.h"

namespace {

int maxPixelLightness(const QImage &img, const QRect &rect) {
    const QRect clamped = rect.intersected(img.rect());
    int best = 0;
    for (int y = clamped.top(); y <= clamped.bottom(); ++y) {
        for (int x = clamped.left(); x <= clamped.right(); ++x) {
            best = std::max(best, img.pixelColor(x, y).lightness());
        }
    }
    return best;
}

int minPixelLightness(const QImage &img, const QRect &rect) {
    const QRect clamped = rect.intersected(img.rect());
    int best = 255;
    for (int y = clamped.top(); y <= clamped.bottom(); ++y) {
        for (int x = clamped.left(); x <= clamped.right(); ++x) {
            best = std::min(best, img.pixelColor(x, y).lightness());
        }
    }
    return best;
}

} // namespace

class ThemeManagerTest : public QObject {
    Q_OBJECT

private slots:
    void cleanup();
    void themeIdRoundTrip();
    void systemThemeBeforeCustomThemePreservesStartupStyle();
    void darkAndLightPalettesHaveExpectedContrast();
    void disabledMenuItemUsesDisabledColorInDarkAndLightThemes();
    void perKeyStudioAvoidsHardcodedWhiteTextInLightTheme();
};

void ThemeManagerTest::cleanup() {
    ThemeManager::applyTheme(AppTheme::System);
}

void ThemeManagerTest::themeIdRoundTrip() {
    QCOMPARE(ThemeManager::fromString("system"), AppTheme::System);
    QCOMPARE(ThemeManager::fromString("dark"), AppTheme::Dark);
    QCOMPARE(ThemeManager::fromString("light"), AppTheme::Light);
    QCOMPARE(ThemeManager::fromString(" DARK "), AppTheme::Dark);
    QCOMPARE(ThemeManager::fromString("Light"), AppTheme::Light);
    QCOMPARE(ThemeManager::fromString("  SyStEm "), AppTheme::System);
    QCOMPARE(ThemeManager::fromString("unknown"), AppTheme::System);
    QCOMPARE(ThemeManager::toString(AppTheme::Dark), QString("dark"));
    QCOMPARE(ThemeManager::toString(AppTheme::Light), QString("light"));
    QCOMPARE(ThemeManager::toString(AppTheme::System), QString("system"));
}

void ThemeManagerTest::systemThemeBeforeCustomThemePreservesStartupStyle() {
    QPointer<QStyle> initialStyle = qApp->style();
    const QPalette initialPalette = qApp->palette();

    ThemeManager::applyTheme(AppTheme::System);

    QCOMPARE(ThemeManager::currentTheme(), AppTheme::System);
    QVERIFY(!initialStyle.isNull());
    QCOMPARE(static_cast<const void *>(qApp->style()), static_cast<const void *>(initialStyle.data()));
    QCOMPARE(qApp->palette(), initialPalette);
    QVERIFY(qApp->styleSheet().isEmpty());
}

void ThemeManagerTest::darkAndLightPalettesHaveExpectedContrast() {
    const QPalette startupPalette = qApp->palette();

    ThemeManager::captureSystemDefaults();
    ThemeManager::applyTheme(AppTheme::Dark);
    QCOMPARE(ThemeManager::currentTheme(), AppTheme::Dark);
    QVERIFY(ThemeManager::isDarkActive());
    const int darkWindowLuma = qApp->palette().color(QPalette::Window).lightness();
    const int darkTextLuma = qApp->palette().color(QPalette::WindowText).lightness();
    QVERIFY(darkWindowLuma < 80);
    QVERIFY(darkTextLuma > 200);

    ThemeManager::applyTheme(AppTheme::Light);
    QCOMPARE(ThemeManager::currentTheme(), AppTheme::Light);
    QVERIFY(!ThemeManager::isDarkActive());
    const int lightWindowLuma = qApp->palette().color(QPalette::Window).lightness();
    const int lightTextLuma = qApp->palette().color(QPalette::WindowText).lightness();
    QVERIFY(lightWindowLuma > 200);
    QVERIFY(lightTextLuma < 60);

    ThemeManager::applyTheme(AppTheme::System);
    QCOMPARE(ThemeManager::currentTheme(), AppTheme::System);
    QVERIFY(qApp->styleSheet().isEmpty());
    QCOMPARE(qApp->palette(), startupPalette);
}

void ThemeManagerTest::disabledMenuItemUsesDisabledColorInDarkAndLightThemes() {
    auto buildMenu = [](QAction *&enabledAct, QAction *&disabledAct) {
        auto *menu = new QMenu();
        enabledAct = menu->addAction("MMMM");
        disabledAct = menu->addAction("MMMM");
        disabledAct->setEnabled(false);
        menu->ensurePolished();
        menu->adjustSize();
        return menu;
    };

    ThemeManager::applyTheme(AppTheme::Dark);
    QAction *darkEnabled = nullptr;
    QAction *darkDisabled = nullptr;
    QScopedPointer<QMenu> darkMenu(buildMenu(darkEnabled, darkDisabled));
    const QImage darkImg = darkMenu->grab().toImage();
    const int darkEnabledMax = maxPixelLightness(darkImg, darkMenu->actionGeometry(darkEnabled).adjusted(4, 2, -4, -2));
    const int darkDisabledMax = maxPixelLightness(darkImg, darkMenu->actionGeometry(darkDisabled).adjusted(4, 2, -4, -2));
    QVERIFY2(darkEnabledMax > 200, qPrintable(QString("darkEnabledMax=%1").arg(darkEnabledMax)));
    QVERIFY2(darkDisabledMax < 180 && darkDisabledMax > 90,
             qPrintable(QString("darkDisabledMax=%1").arg(darkDisabledMax)));

    ThemeManager::applyTheme(AppTheme::Light);
    QAction *lightEnabled = nullptr;
    QAction *lightDisabled = nullptr;
    QScopedPointer<QMenu> lightMenu(buildMenu(lightEnabled, lightDisabled));
    const QImage lightImg = lightMenu->grab().toImage();
    const int lightEnabledMin = minPixelLightness(lightImg, lightMenu->actionGeometry(lightEnabled).adjusted(4, 2, -4, -2));
    const int lightDisabledMin = minPixelLightness(lightImg, lightMenu->actionGeometry(lightDisabled).adjusted(4, 2, -4, -2));
    QVERIFY2(lightEnabledMin < 60, qPrintable(QString("lightEnabledMin=%1").arg(lightEnabledMin)));
    QVERIFY2(lightDisabledMin > 100 && lightDisabledMin < 200,
             qPrintable(QString("lightDisabledMin=%1").arg(lightDisabledMin)));
}

void ThemeManagerTest::perKeyStudioAvoidsHardcodedWhiteTextInLightTheme() {
    ThemeManager::applyTheme(AppTheme::Light);
    PerKeyStudioDialog dlg(nullptr, nullptr);
    QVERIFY(!dlg.styleSheet().contains("#FFFFFF", Qt::CaseInsensitive));
    const QRegularExpression whiteTextRegex(
        QStringLiteral("(?:^|[;\\s])color\\s*:\\s*#FFFFFF"),
        QRegularExpression::CaseInsensitiveOption);
    const auto labels = dlg.findChildren<QLabel *>();
    QVERIFY(!labels.isEmpty());
    for (QLabel *lbl : labels) {
        if (lbl->objectName() == "colorChip") continue;
        QVERIFY(!lbl->styleSheet().contains(whiteTextRegex));
    }
    const auto buttons = dlg.findChildren<QPushButton *>();
    QVERIFY(!buttons.isEmpty());
    for (QPushButton *btn : buttons) {
        QVERIFY(!btn->styleSheet().contains(whiteTextRegex));
    }
}

int main(int argc, char *argv[]) {
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);
    ThemeManager::captureSystemDefaults();

    int status = 0;
    ThemeManagerTest themeTest;
    status |= QTest::qExec(&themeTest, argc, argv);

    return status != 0 ? 1 : 0;
}

#include "test_ui_features.moc"
