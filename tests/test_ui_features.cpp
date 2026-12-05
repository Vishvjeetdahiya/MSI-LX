#include <QApplication>
#include <QLabel>
#include <QPalette>
#include <QtTest>

#include "keyboard/perkeystudiodialog.h"
#include "thememanager.h"

class ThemeManagerTest : public QObject {
    Q_OBJECT

private slots:
    void cleanup();
    void themeIdRoundTrip();
    void darkAndLightPalettesHaveExpectedContrast();
    void perKeyStudioAvoidsHardcodedWhiteTextInLightTheme();
};

void ThemeManagerTest::cleanup() {
    ThemeManager::applyTheme(AppTheme::System);
}

void ThemeManagerTest::themeIdRoundTrip() {
    QCOMPARE(ThemeManager::fromString("system"), AppTheme::System);
    QCOMPARE(ThemeManager::fromString("dark"), AppTheme::Dark);
    QCOMPARE(ThemeManager::fromString("light"), AppTheme::Light);
    QCOMPARE(ThemeManager::fromString("unknown"), AppTheme::System);
    QCOMPARE(ThemeManager::toString(AppTheme::Dark), QString("dark"));
    QCOMPARE(ThemeManager::toString(AppTheme::Light), QString("light"));
    QCOMPARE(ThemeManager::toString(AppTheme::System), QString("system"));
}

void ThemeManagerTest::darkAndLightPalettesHaveExpectedContrast() {
    ThemeManager::captureSystemDefaults();
    ThemeManager::applyTheme(AppTheme::Dark);
    QVERIFY(ThemeManager::isDarkActive());
    const int darkWindowLuma = qApp->palette().color(QPalette::Window).lightness();
    const int darkTextLuma = qApp->palette().color(QPalette::WindowText).lightness();
    QVERIFY(darkWindowLuma < 80);
    QVERIFY(darkTextLuma > 200);

    ThemeManager::applyTheme(AppTheme::Light);
    QVERIFY(!ThemeManager::isDarkActive());
    const int lightWindowLuma = qApp->palette().color(QPalette::Window).lightness();
    const int lightTextLuma = qApp->palette().color(QPalette::WindowText).lightness();
    QVERIFY(lightWindowLuma > 200);
    QVERIFY(lightTextLuma < 60);

    ThemeManager::applyTheme(AppTheme::System);
    QCOMPARE(ThemeManager::currentTheme(), AppTheme::System);
}

void ThemeManagerTest::perKeyStudioAvoidsHardcodedWhiteTextInLightTheme() {
    ThemeManager::applyTheme(AppTheme::Light);
    PerKeyStudioDialog dlg(nullptr, nullptr);
    QVERIFY(!dlg.styleSheet().contains("#FFFFFF", Qt::CaseInsensitive));
    const auto labels = dlg.findChildren<QLabel *>();
    QVERIFY(!labels.isEmpty());
    for (QLabel *lbl : labels) {
        if (lbl->objectName() == "colorChip") continue;
        QVERIFY(!lbl->styleSheet().contains("color: #FFFFFF", Qt::CaseInsensitive));
    }
}

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    ThemeManager::captureSystemDefaults();

    int status = 0;
    ThemeManagerTest themeTest;
    status |= QTest::qExec(&themeTest, argc, argv);

    return status != 0 ? 1 : 0;
}

#include "test_ui_features.moc"
