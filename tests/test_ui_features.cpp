#include <QAction>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QGridLayout>
#include <QTemporaryDir>
#include <QImage>
#include <QLabel>
#include <QLayout>
#include <QMainWindow>
#include <QMenu>
#include <QPalette>
#include <QPixmap>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QStyle>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>
#include <QtMath>
#include <QtTest>

#include <algorithm>
#include <cmath>

#include "keyboard/klc_controller.h"
#include "keyboard/klc_protocol.h"
#include "keyboard/screen_sampler.h"
#include "keyboard/perkeystudiodialog.h"
#include "statusdialog.h"
#include "thememanager.h"
#include "titlebar.h"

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
    dlg.setEditLayoutMode(true);
    for (QLabel *lbl : dlg.findChildren<QLabel *>()) {
        if (lbl->objectName() == "colorChip") continue;
        QVERIFY(!lbl->styleSheet().contains(whiteTextRegex));
    }
    for (QPushButton *btn : dlg.findChildren<QPushButton *>()) {
        QVERIFY(!btn->styleSheet().contains(whiteTextRegex));
    }
}

class TitleBarTest : public QObject {
    Q_OBJECT

private slots:
    void cleanup();
    void buttonsOrderedRightWithMenuNextToMinimize();
    void menuButtonIconHasVisibleSettingsGear();
    void titleBarVisibleInsideCentralGridLayout();
    void maximizeToggleUpdatesButtonState();
    void hitTestEdgesDetectsBordersAndCorners();
    void clampedWindowSizeRespectsMinimum();
    void buttonsAndDoubleClickEmitSignals();
    void themeSwitchUpdatesTitleBarIcons();
    void menuButtonOpensAttachedMenu();
    void draggingBlankSpaceMovesWindowAfterThreshold();
};

void TitleBarTest::cleanup() {
    ThemeManager::applyTheme(AppTheme::System);
}

void TitleBarTest::buttonsOrderedRightWithMenuNextToMinimize() {
    TitleBar bar;
    bar.resize(640, 36);
    bar.show();
    bar.ensurePolished();
    if (bar.layout()) {
        bar.layout()->activate();
    }
    QApplication::processEvents();

    QCOMPARE(bar.height(), 36);

    QToolButton *menuBtn = bar.menuButton();
    QToolButton *minBtn = bar.minimizeButton();
    QToolButton *maxBtn = bar.maximizeButton();
    QToolButton *closeBtn = bar.closeButton();
    QVERIFY(menuBtn != nullptr);
    QVERIFY(minBtn != nullptr);
    QVERIFY(maxBtn != nullptr);
    QVERIFY(closeBtn != nullptr);

    QVERIFY(menuBtn->x() < minBtn->x());
    QVERIFY(minBtn->x() < maxBtn->x());
    QVERIFY(maxBtn->x() < closeBtn->x());

    QVERIFY(menuBtn->x() >= bar.width() / 2);

    QCOMPARE(menuBtn->y(), minBtn->y());
    QCOMPARE(minBtn->y(), maxBtn->y());
    QCOMPARE(maxBtn->y(), closeBtn->y());
    QCOMPARE(menuBtn->height(), minBtn->height());
    QCOMPARE(minBtn->height(), maxBtn->height());
    QCOMPARE(maxBtn->height(), closeBtn->height());
    QCOMPARE(menuBtn->size(), QSize(32, 28));
    QCOMPARE(closeBtn->size(), QSize(32, 28));
}

void TitleBarTest::menuButtonIconHasVisibleSettingsGear() {
    TitleBar bar;
    bar.resize(640, 36);
    bar.ensurePolished();

    QToolButton *menuBtn = bar.menuButton();
    QVERIFY(menuBtn != nullptr);
    const QIcon icon = menuBtn->icon();
    QVERIFY(!icon.isNull());

    const QSize iconSz = menuBtn->iconSize();
    QVERIFY(iconSz.width() >= 12 && iconSz.height() >= 12);
    const QImage img = icon.pixmap(iconSz).toImage();
    QVERIFY(!img.isNull());
    QVERIFY(img.width() >= 12 && img.height() >= 12);

    const int cx = img.width() / 2;
    const int cy = img.height() / 2;
    QCOMPARE(img.pixelColor(cx, cy).alpha(), 0);
    QCOMPARE(img.pixelColor(0, 0).alpha(), 0);
    QCOMPARE(img.pixelColor(img.width() - 1, img.height() - 1).alpha(), 0);

    int opaqueCount = 0;
    for (int y = 0; y < img.height(); ++y) {
        for (int x = 0; x < img.width(); ++x) {
            if (img.pixelColor(x, y).alpha() > 128) {
                ++opaqueCount;
            }
        }
    }
    QVERIFY2(opaqueCount > 20, qPrintable(QString("expected gear pixels > 20, got %1").arg(opaqueCount)));
}

void TitleBarTest::titleBarVisibleInsideCentralGridLayout() {
    QMainWindow win;
    win.setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    auto *central = new QWidget(&win);
    auto *grid = new QGridLayout(central);
    auto *tabs = new QTabWidget(central);
    tabs->addTab(new QWidget(), QStringLiteral("Overview"));
    auto *bar = new TitleBar(central);

    grid->setContentsMargins(1, 1, 1, 1);
    grid->setSpacing(0);
    grid->addWidget(bar, 0, 0);
    grid->addWidget(tabs, 1, 0);
    grid->setRowStretch(0, 0);
    grid->setRowStretch(1, 1);
    win.setCentralWidget(central);
    win.resize(580, 480);
    win.show();
    QApplication::processEvents();

    QVERIFY(bar->isVisible());
    QCOMPARE(bar->height(), 36);
    QVERIFY(bar->width() >= 576);
    QVERIFY(bar->y() < tabs->y());
}

void TitleBarTest::maximizeToggleUpdatesButtonState() {
    TitleBar bar;
    QVERIFY(!bar.isMaximizedState());
    QCOMPARE(bar.maximizeButton()->toolTip(), QString("Maximize"));
    const QImage normalImg = bar.maximizeButton()->icon().pixmap(bar.maximizeButton()->iconSize()).toImage();

    bar.setMaximizedState(true);
    QVERIFY(bar.isMaximizedState());
    QCOMPARE(bar.maximizeButton()->toolTip(), QString("Restore"));
    const QImage maximizedImg = bar.maximizeButton()->icon().pixmap(bar.maximizeButton()->iconSize()).toImage();
    QVERIFY(normalImg != maximizedImg);

    bar.setMaximizedState(false);
    QVERIFY(!bar.isMaximizedState());
    QCOMPARE(bar.maximizeButton()->toolTip(), QString("Maximize"));
}

void TitleBarTest::hitTestEdgesDetectsBordersAndCorners() {
    const QRect rect(100, 100, 600, 500);
    QCOMPARE(hitTestWindowEdges(rect, QPoint(101, 101)), Qt::TopEdge | Qt::LeftEdge);
    QCOMPARE(hitTestWindowEdges(rect, QPoint(698, 350)), Qt::RightEdge);
    QCOMPARE(hitTestWindowEdges(rect, QPoint(400, 598)), Qt::BottomEdge);
    QCOMPARE(hitTestWindowEdges(rect, QPoint(400, 350)), Qt::Edges{});
    QCOMPARE(hitTestWindowEdges(rect, QPoint(699, 599)), Qt::BottomEdge | Qt::RightEdge);
    QCOMPARE(hitTestWindowEdges(rect, QPoint(100, 350)), Qt::LeftEdge);
    QCOMPARE(hitTestWindowEdges(rect, QPoint(400, 100)), Qt::TopEdge);
    QCOMPARE(hitTestWindowEdges(rect, QPoint(50, 50)), Qt::Edges{});
}

void TitleBarTest::clampedWindowSizeRespectsMinimum() {
    QCOMPARE(clampWindowSize(QSize(400, 300)), QSize(580, 480));
    QCOMPARE(clampWindowSize(QSize(960, 700)), QSize(960, 700));
    QCOMPARE(clampWindowSize(QSize(400, 700)), QSize(580, 700));
    QCOMPARE(clampWindowSize(QSize(960, 300)), QSize(960, 480));
}

void TitleBarTest::buttonsAndDoubleClickEmitSignals() {
    TitleBar bar;
    bar.resize(640, 36);
    bar.show();
    if (bar.layout()) {
        bar.layout()->activate();
    }
    QApplication::processEvents();

    QSignalSpy minSpy(&bar, &TitleBar::minimizeRequested);
    QSignalSpy maxSpy(&bar, &TitleBar::maximizeRestoreRequested);
    QSignalSpy closeSpy(&bar, &TitleBar::closeRequested);

    QTest::mouseClick(bar.minimizeButton(), Qt::LeftButton);
    QCOMPARE(minSpy.count(), 1);

    QTest::mouseClick(bar.maximizeButton(), Qt::LeftButton);
    QCOMPARE(maxSpy.count(), 1);

    QTest::mouseClick(bar.closeButton(), Qt::LeftButton);
    QCOMPARE(closeSpy.count(), 1);

    QTest::mouseDClick(&bar, Qt::LeftButton, Qt::NoModifier, QPoint(bar.width() / 2, bar.height() / 2));
    QCOMPARE(maxSpy.count(), 2);
}

void TitleBarTest::themeSwitchUpdatesTitleBarIcons() {
    ThemeManager::applyTheme(AppTheme::Dark);
    TitleBar bar;
    bar.ensurePolished();
    QApplication::processEvents();

    const QSize iconSz = bar.menuButton()->iconSize();
    const QImage darkImg = bar.menuButton()->icon().pixmap(iconSz).toImage();
    const int sampleY = qRound(darkImg.height() * 4.5 / 16.0);
    const QColor darkRing = darkImg.pixelColor(darkImg.width() / 2, sampleY);
    QVERIFY2(darkRing.alpha() > 128 && darkRing.lightness() > 180,
             qPrintable(QString("darkRing alpha=%1 luma=%2").arg(darkRing.alpha()).arg(darkRing.lightness())));

    ThemeManager::applyTheme(AppTheme::Light);
    QApplication::processEvents();

    const QImage lightImg = bar.menuButton()->icon().pixmap(iconSz).toImage();
    const QColor lightRing = lightImg.pixelColor(lightImg.width() / 2, sampleY);
    QVERIFY2(lightRing.alpha() > 128 && lightRing.lightness() < 80,
             qPrintable(QString("lightRing alpha=%1 luma=%2").arg(lightRing.alpha()).arg(lightRing.lightness())));
}

void TitleBarTest::menuButtonOpensAttachedMenu() {
    TitleBar bar;
    bar.resize(640, 36);
    bar.show();
    if (bar.layout()) {
        bar.layout()->activate();
    }
    QApplication::processEvents();

    QMenu menu;
    menu.addAction("Action One");
    bar.setMenu(&menu);

    bool menuShown = false;
    QObject::connect(&menu, &QMenu::aboutToShow, &menu, [&]() {
        menuShown = true;
        QTimer::singleShot(0, &menu, &QMenu::close);
    });

    QTest::mouseClick(bar.menuButton(), Qt::LeftButton);
    QVERIFY(menuShown);
}

void TitleBarTest::draggingBlankSpaceMovesWindowAfterThreshold() {
    QWidget host;
    host.resize(640, 200);
    host.move(100, 100);
    auto *bar = new TitleBar(&host);
    bar->setGeometry(0, 0, 640, 36);
    host.show();
    QApplication::processEvents();

    const QPoint startWinPos = host.pos();
    const QPoint pressLocal(200, 18);
    const QPoint pressGlobal = bar->mapToGlobal(pressLocal);

    QMouseEvent pressEvent(QEvent::MouseButtonPress, QPointF(pressLocal), QPointF(pressGlobal),
                            Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(bar, &pressEvent);

    const QPoint tinyDelta(1, 1);
    QMouseEvent smallMove(QEvent::MouseMove, QPointF(pressLocal + tinyDelta),
                          QPointF(pressGlobal + tinyDelta), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(bar, &smallMove);
    QCOMPARE(host.pos(), startWinPos);

    const int threshold = qMax(12, QApplication::startDragDistance() + 6);
    const QPoint dragDelta(threshold, threshold / 2);
    QMouseEvent dragMove(QEvent::MouseMove, QPointF(pressLocal + dragDelta),
                         QPointF(pressGlobal + dragDelta), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(bar, &dragMove);
    QCOMPARE(host.pos(), startWinPos + dragDelta);

    QMouseEvent releaseEvent(QEvent::MouseButtonRelease, QPointF(pressLocal + dragDelta),
                              QPointF(pressGlobal + dragDelta), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(bar, &releaseEvent);
}

class StatusDialogTest : public QObject {
    Q_OBJECT

private slots:
    void cleanup();
    void displaysDevelopmentDisclaimerAndSnapshot();
    void refreshUpdatesLabelsFromProvider();
    void handlesDisconnectedDriversGracefully();
};

void StatusDialogTest::cleanup() {
    ThemeManager::applyTheme(AppTheme::System);
}

void StatusDialogTest::displaysDevelopmentDisclaimerAndSnapshot() {
    StatusDialog dlg([]() {
        HardwareStatusSnapshot snap;
        snap.appVersion = QStringLiteral("0.5.2");
        snap.msiEcLoaded = true;
        snap.ecFirmwareVersion = QStringLiteral("14K2EMS1.105");
        snap.helperConnected = true;
        snap.cpuTempC = 54;
        snap.fan1Rpm = 2400;
        snap.onlineThreads = 12;
        return snap;
    });

    const QString summary = dlg.formattedStatusSummary();
    QVERIFY(summary.contains(QStringLiteral("0.5.2")));
    QVERIFY(summary.contains(QStringLiteral("14K2EMS1.105")));
    QVERIFY(summary.contains(QStringLiteral("54 °C")));
    QVERIFY(summary.contains(QStringLiteral("2400 RPM")));
    QVERIFY(summary.contains(QStringLiteral("12 / 22")));

    QString allLabelText;
    for (const QLabel *lbl : dlg.findChildren<QLabel *>()) {
        allLabelText += lbl->text() + QLatin1Char('\n');
    }
    QVERIFY(allLabelText.contains(QStringLiteral("under active development"), Qt::CaseInsensitive));
    QVERIFY(allLabelText.contains(QStringLiteral("not responsible"), Qt::CaseInsensitive));
}

void StatusDialogTest::refreshUpdatesLabelsFromProvider() {
    HardwareStatusSnapshot snap;
    snap.appVersion = QStringLiteral("0.5.2");
    snap.cpuTempC = 45;
    snap.activeProfileName = QStringLiteral("Balanced");

    StatusDialog dlg([&snap]() { return snap; });
    QVERIFY(dlg.formattedStatusSummary().contains(QStringLiteral("45 °C")));
    QVERIFY(dlg.formattedStatusSummary().contains(QStringLiteral("Balanced")));

    snap.cpuTempC = 61;
    snap.activeProfileName = QStringLiteral("Performance");
    dlg.refreshStatus();

    const QString updatedSummary = dlg.formattedStatusSummary();
    QVERIFY(updatedSummary.contains(QStringLiteral("61 °C")));
    QVERIFY(updatedSummary.contains(QStringLiteral("Performance")));
}

void StatusDialogTest::handlesDisconnectedDriversGracefully() {
    StatusDialog dlg([]() { return HardwareStatusSnapshot{}; });

    const QString summary = dlg.formattedStatusSummary();
    QVERIFY(!summary.isEmpty());
    QVERIFY(summary.contains(QStringLiteral("Not detected"), Qt::CaseInsensitive));
    QVERIFY(summary.contains(QStringLiteral("Unavailable"), Qt::CaseInsensitive));
    QVERIFY(summary.contains(QStringLiteral("—")));
}

class WindowActionsTest : public QObject {
    Q_OBJECT

private slots:
    void closePolicyRespectsCloseToTrayToggle();
    void resizePresetClearsMaximizedAndAppliesSize();
};

void WindowActionsTest::closePolicyRespectsCloseToTrayToggle() {
    QVERIFY(shouldHideOnClose(true, true));
    QVERIFY(!shouldHideOnClose(false, true));
    QVERIFY(!shouldHideOnClose(true, false));
}

void WindowActionsTest::resizePresetClearsMaximizedAndAppliesSize() {
    QWidget w;
    w.setMinimumSize(580, 480);
    w.showMaximized();
    applyFramelessPresetSize(&w, QSize(760, 580));
    QVERIFY(!w.isMaximized());
    QCOMPARE(w.size(), QSize(760, 580));
    applyFramelessPresetSize(&w, QSize(300, 200));
    QCOMPARE(w.size(), QSize(580, 480));
}

class PerKeyLayoutTest : public QObject {
    Q_OBJECT

private slots:
    void cleanup();
    void builtInPresetsContainExpectedLaptopLayouts();
    void finalLayoutPresetMatchesExactPhysicalSpecification();
    void addMoveRemoveSaveAndReloadCustomPreset();
    void dragKeyInEditModeMovesPositionWithSnap();
    void jsonExportImportRoundTrip();
    void keyEditorPrioritizesMissingKeysAndFullSizeColorModesAdapt();
    void saveColorModeUpdatesEffectModeAndDeletingClearsIt();
    void unrestrictedKeyDimensionsWorkForTinyAndLargeKeys();
    void widthAndHeightShareEqualSquareUnit();
    void uniformGapSeparatesAdjacentKeysEqually();
    void vectorZoomScalesKeysGapsAndGridProportionally();
    void firmwarePacketsIncludeZeroHidReportId();
    void ambientSamplerDownsamplesAndInterpolatesQuadrants();
};

void PerKeyLayoutTest::cleanup() {
    ThemeManager::applyTheme(AppTheme::System);
    for (const QString &name : KeyboardLayoutStore::customPresetNames()) {
        KeyboardLayoutStore::deleteCustomPreset(name);
    }
    for (const QString &mode : KeyboardLayoutStore::customColorModeNames()) {
        KeyboardLayoutStore::deleteCustomColorMode(mode);
    }
    KeyboardLayoutStore::setActivePerKeyEffectMode({});
    KeyboardLayoutStore::setActivePresetName(KeyboardLayoutStore::defaultPresetName());
}

void PerKeyLayoutTest::builtInPresetsContainExpectedLaptopLayouts() {
    const QList<KeyboardLayoutPreset> presets = KeyboardLayoutStore::loadAllPresets();
    QCOMPARE(KeyboardLayoutStore::builtInPresetNames(),
             QStringList({QStringLiteral("MSI Stealth-14-AI-Studio-A1VFG")}));
    QCOMPARE(KeyboardLayoutStore::defaultPresetName(),
             QStringLiteral("MSI Stealth-14-AI-Studio-A1VFG"));
    QCOMPARE(presets.size(), 1);
    QCOMPARE(presets.first().name, QStringLiteral("MSI Stealth-14-AI-Studio-A1VFG"));

    // Verify Per-Key Studio kept only the 7 desired color modes and removed the unwanted ones
    const QStringList modes = KeyboardLayoutStore::builtInColorModeNames();
    QCOMPARE(modes, QStringList({
        QStringLiteral("Default Violet"),
        QStringLiteral("Fire & Magma"),
        QStringLiteral("Rainbow Wave"),
        QStringLiteral("Sunset Horizon Gradient"),
        QStringLiteral("Ocean Abyss Gradient"),
        QStringLiteral("Pastel Candy Dream"),
        QStringLiteral("Interstellar Cosmic Wave")
    }));
    const QStringList removedModes = {
        QStringLiteral("Alternating Red & Blue"),
        QStringLiteral("Red Border - Blue Core"),
        QStringLiteral("Blue Border - Red Core"),
        QStringLiteral("Dual Wave: Red & Blue"),
        QStringLiteral("Crossfire: Red & Blue"),
        QStringLiteral("Neon Cyberpunk Sunset"),
        QStringLiteral("Emerald & Gold Luxury"),
        QStringLiteral("Midnight Purple & Cyan"),
        QStringLiteral("Tokyo Drift Neon"),
        QStringLiteral("Vampire Blood & Obsidian"),
        QStringLiteral("Solar Flare & Amber"),
        QStringLiteral("Matrix Code Reloaded")
    };
    for (const QString &gone : removedModes) {
        QVERIFY(!modes.contains(gone));
    }

    // Verify Effect Modes enum matches the 8 remaining modes (PlasmaSwirl/MatrixRain/Starlight removed)
    QCOMPARE(static_cast<int>(KeyboardLightingMode::Aurora), 6);
    QCOMPARE(static_cast<int>(KeyboardLightingMode::Off), 7);
    QCOMPARE(static_cast<int>(KeyboardLightingMode::Ambient), 8);

    // Verify Zoom +/-/100% buttons were removed from PerKeyStudioDialog
    PerKeyStudioDialog studio(nullptr, nullptr);
    for (const QPushButton *btn : studio.findChildren<QPushButton *>()) {
        QVERIFY(btn->text() != QStringLiteral("-"));
        QVERIFY(btn->text() != QStringLiteral("+"));
        QVERIFY(btn->text() != QStringLiteral("100%"));
    }
}

void PerKeyLayoutTest::finalLayoutPresetMatchesExactPhysicalSpecification() {
    const QString presetName = QStringLiteral("MSI Stealth-14-AI-Studio-A1VFG");
    QVERIFY(KeyboardLayoutStore::builtInPresetNames().contains(presetName));
    const KeyboardLayoutPreset finalPreset = KeyboardLayoutStore::builtInPreset(presetName);
    QCOMPARE(finalPreset.name, presetName);
    QCOMPARE(finalPreset.keys.size(), 83);

    int rowCounts[6] = {0, 0, 0, 0, 0, 0};
    double rowMaxRight[6] = {0, 0, 0, 0, 0, 0};
    QSet<QString> ids;
    QStringList ledIds;
    QStringList homingIds;

    for (const auto &k : finalPreset.keys) {
        QVERIFY(k.row >= 0 && k.row <= 5);
        QVERIFY(!ids.contains(k.id));
        ids.insert(k.id);
        rowCounts[k.row]++;
        rowMaxRight[k.row] = std::max(rowMaxRight[k.row], k.x + k.unitWidth);
        if (k.hasLedDot) ledIds.append(k.id);
        if (k.hasHomingBar) homingIds.append(k.id);
    }

    QCOMPARE(rowCounts[0], 16);
    QCOMPARE(rowCounts[1], 14);
    QCOMPARE(rowCounts[2], 14);
    QCOMPARE(rowCounts[3], 13);
    QCOMPARE(rowCounts[4], 12);
    QCOMPARE(rowCounts[5], 14);

    for (int r = 0; r < 6; ++r) {
        QVERIFY2(std::abs(rowMaxRight[r] - 14.50) < 1e-4,
                 qPrintable(QString("Row %1 ended at %2").arg(r).arg(rowMaxRight[r])));
    }

    QCOMPARE(ledIds, QStringList({"esc", "f5", "power", "caps_lock"}));
    QCOMPARE(homingIds, QStringList({"w", "f", "j"}));

    // Verify all 7 remaining static color modes resolve cleanly for every hardware key on MSI Stealth-14-AI-Studio-A1VFG
    for (const QString &mode : KeyboardLayoutStore::builtInColorModeNames()) {
        const QMap<int, QColor> map = KeyboardLayoutStore::resolveColorMode(mode, finalPreset.keys);
        QCOMPARE(map.size(), 83);
        for (const QColor &c : map) {
            QVERIFY(c.isValid());
        }
    }

    // Built-in static modes must always use the recoded 83-key layout mapping
    const QMap<int, QColor> fire = KeyboardLayoutStore::resolveColorMode(QStringLiteral("Fire & Magma"), finalPreset.keys);
    QCOMPARE(fire.value(41), QColor("#FDE047"));  // Esc (Row 0)
    QCOMPARE(fire.value(224), QColor("#7F1D1D")); // Ctrl (Row 5)
    QCOMPARE(fire.value(75), QColor("#DC2626"));  // PgUp (Row 5 arrow top)
    QCOMPARE(fire.value(79), QColor("#EF4444"));  // Right arrow (Row 5 arrow bottom)

    const QMap<int, QColor> cosmic = KeyboardLayoutStore::resolveColorMode(QStringLiteral("Interstellar Cosmic Wave"), finalPreset.keys);
    QCOMPARE(cosmic.value(44), QColor("#06B6D4"));  // Spacebar focal cyan
    QCOMPARE(cosmic.value(228), QColor("#06B6D4")); // Copilot focal cyan
    QCOMPARE(cosmic.value(75), QColor("#EC4899"));  // PgUp arrow cluster pink
    QCOMPARE(cosmic.value(78), QColor("#EC4899"));  // PgDn arrow cluster pink

    // Verify JSON round-trip preserves preset metadata
    QString err;
    KeyboardLayoutPreset roundTripped;
    QVERIFY(KeyboardLayoutStore::presetFromJson(KeyboardLayoutStore::presetToJson(finalPreset), roundTripped, &err));
    QCOMPARE(roundTripped.keys.size(), 83);

    // Load into studio UI cleanly and inspect bottom arrow cluster
    PerKeyStudioDialog studio(nullptr, nullptr);
    QVERIFY(studio.selectLayoutPreset(presetName, false));
    KeyboardCanvasWidget *canvas = studio.keyboardCanvas();
    QCOMPARE(canvas->allKeys().size(), 83);
    QVERIFY(canvas->findKeyById(QStringLiteral("spacebar")) != nullptr);
    QVERIFY(canvas->findKeyById(QStringLiteral("backslash_2")) != nullptr);
    QVERIFY(canvas->findKeyById(QStringLiteral("pgup")) != nullptr);
    QVERIFY(canvas->findKeyById(QStringLiteral("right_arrow")) != nullptr);
}

void PerKeyLayoutTest::addMoveRemoveSaveAndReloadCustomPreset() {
    PerKeyStudioDialog dlg(nullptr, nullptr);
    KeyboardCanvasWidget *canvas = dlg.keyboardCanvas();
    QVERIFY(canvas != nullptr);
    const int initialCount = canvas->allKeys().size();
    QVERIFY(initialCount >= 75);

    // Add a missing key (e.g. Home key MSI 74) at a custom physical position
    KeyDefinition homeDef;
    homeDef.label = QStringLiteral("HOME");
    homeDef.msiCode = 74;
    homeDef.x = 15.5;
    homeDef.y = 1.0;
    homeDef.unitWidth = 1.25;
    homeDef.unitHeight = 1.0;
    homeDef.groupFlags = GroupNav;

    dlg.setEditLayoutMode(true);
    QVERIFY(dlg.isEditLayoutMode());
    QVERIFY(dlg.addKeyToLayout(homeDef));
    QCOMPARE(canvas->allKeys().size(), initialCount + 1);

    KeyCapButton *addedBtn = canvas->findKey(74);
    QVERIFY(addedBtn != nullptr);
    const QString addedId = addedBtn->keyId();

    // Move key to where it physically sits on another laptop
    QVERIFY(canvas->moveKey(addedId, 16.25, 2.5));
    QCOMPARE(addedBtn->posX(), 16.25);
    QCOMPARE(addedBtn->posY(), 2.5);

    // Remove a key that might not exist on another model (e.g. Copilot)
    KeyCapButton *copilotBtn = canvas->findKeyById(QStringLiteral("copilot"));
    QVERIFY(copilotBtn != nullptr);
    QCOMPARE(canvas->removeKeysById({QStringLiteral("copilot")}), 1);
    QCOMPARE(canvas->allKeys().size(), initialCount);

    // Save preset under a custom laptop name
    const QString customPreset = QStringLiteral("Custom 16inch Test Laptop");
    QVERIFY(dlg.saveLayoutPresetAs(customPreset));

    // Re-open PerKeyStudioDialog fresh and verify persistence + restoration
    PerKeyStudioDialog dlgReloaded(nullptr, nullptr);
    QCOMPARE(dlgReloaded.layoutPresetCombo()->currentText(), customPreset);
    KeyboardCanvasWidget *reloadedCanvas = dlgReloaded.keyboardCanvas();
    QCOMPARE(reloadedCanvas->allKeys().size(), initialCount);
    QVERIFY(reloadedCanvas->findKeyById(QStringLiteral("copilot")) == nullptr);

    KeyCapButton *reloadedHome = reloadedCanvas->findKey(74);
    QVERIFY(reloadedHome != nullptr);
    QCOMPARE(reloadedHome->posX(), 16.25);
    QCOMPARE(reloadedHome->posY(), 2.5);
    QCOMPARE(reloadedHome->unitWidth(), 1.25);

    // Deleting custom preset reverts to default
    QVERIFY(dlgReloaded.deleteLayoutPreset(customPreset, false));
    QCOMPARE(dlgReloaded.layoutPresetCombo()->currentText(), KeyboardLayoutStore::defaultPresetName());
}

void PerKeyLayoutTest::dragKeyInEditModeMovesPositionWithSnap() {
    PerKeyStudioDialog dlg(nullptr, nullptr);
    dlg.resize(1040, 740);
    dlg.show();
    QApplication::processEvents();

    dlg.setEditLayoutMode(true);
    KeyboardCanvasWidget *canvas = dlg.keyboardCanvas();
    KeyCapButton *escBtn = canvas->findKeyById(QStringLiteral("esc"));
    QVERIFY(escBtn != nullptr);
    const double startX = escBtn->posX();
    const double startY = escBtn->posY();

    const QPoint localCenter(escBtn->width() / 2, escBtn->height() / 2);
    const QPoint startGlobal = escBtn->mapToGlobal(localCenter);
    const QPoint dragDelta(escBtn->width() * 2, escBtn->height());

    QMouseEvent pressEvt(QEvent::MouseButtonPress, QPointF(localCenter), QPointF(startGlobal),
                         Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(escBtn, &pressEvt);

    QMouseEvent moveEvt(QEvent::MouseMove, QPointF(localCenter + dragDelta),
                        QPointF(startGlobal + dragDelta), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(escBtn, &moveEvt);

    QMouseEvent releaseEvt(QEvent::MouseButtonRelease, QPointF(localCenter + dragDelta),
                           QPointF(startGlobal + dragDelta), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(escBtn, &releaseEvt);
    QApplication::processEvents();

    QVERIFY2(escBtn->posX() > startX + 0.5, qPrintable(QString("expected X moved from %1, got %2").arg(startX).arg(escBtn->posX())));
    QVERIFY2(escBtn->posY() > startY + 0.25, qPrintable(QString("expected Y moved from %1, got %2").arg(startY).arg(escBtn->posY())));
    // Snapped cleanly to fine 0.05u grid increments
    QCOMPARE(escBtn->posX(), std::round(escBtn->posX() * 20.0) / 20.0);
    QCOMPARE(escBtn->posY(), std::round(escBtn->posY() * 20.0) / 20.0);
}

void PerKeyLayoutTest::jsonExportImportRoundTrip() {
    KeyboardLayoutPreset src = KeyboardLayoutStore::builtInPreset(KeyboardLayoutStore::defaultPresetName());
    src.name = QStringLiteral("Portable MSI Generalized Preset");
    src.isBuiltIn = false;
    src.snapGrid = 0.01;
    src.keyGap = 0.14;

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString path = tempDir.filePath(QStringLiteral("msi_layout.json"));

    QString err;
    QVERIFY2(KeyboardLayoutStore::exportPresetToFile(src, path, &err), qPrintable(err));

    KeyboardLayoutPreset loaded;
    QVERIFY2(KeyboardLayoutStore::importPresetFromFile(path, loaded, &err), qPrintable(err));
    QCOMPARE(loaded.name, src.name);
    QCOMPARE(loaded.snapGrid, 0.01);
    QCOMPARE(loaded.keyGap, 0.14);
    QCOMPARE(loaded.keys.size(), src.keys.size());
    QCOMPARE(loaded.keys.last().msiCode, src.keys.last().msiCode);
    QCOMPARE(loaded.keys.last().x, src.keys.last().x);
    QCOMPARE(loaded.keys.last().y, src.keys.last().y);
}

void PerKeyLayoutTest::keyEditorPrioritizesMissingKeysAndFullSizeColorModesAdapt() {
    PerKeyStudioDialog studio(nullptr, nullptr);
    const QList<KeyDefinition> compactKeys = studio.keyboardCanvas()->layoutKeys();

    KeyDefinition initial;
    initial.x = 16.0;
    initial.y = 2.0;
    KeyEditorDialog editor(true, compactKeys, initial, nullptr, {}, &studio);

    const auto combos = editor.findChildren<QComboBox *>();
    QComboBox *catalogCombo = nullptr;
    for (QComboBox *c : combos) {
        if (c->count() > 20) {
            catalogCombo = c;
            break;
        }
    }
    QVERIFY(catalogCombo != nullptr);
    QVERIFY(catalogCombo->itemText(1).startsWith(QStringLiteral("[Missing]")));

    const int npPlusIdx = catalogCombo->findText(QStringLiteral("Numpad + (2u Tall)"), Qt::MatchContains);
    QVERIFY(npPlusIdx > 0);
    catalogCombo->setCurrentIndex(npPlusIdx);

    const KeyDefinition chosen = editor.resultDefinition();
    QCOMPARE(chosen.msiCode, 87);
    QCOMPARE(chosen.label, QStringLiteral("NP +"));
    QCOMPARE(chosen.unitHeight, 2.0);
    QCOMPARE(chosen.x, 16.0);
    QCOMPARE(chosen.y, 2.0);
    QVERIFY((chosen.groupFlags & GroupNumpad) != 0);

    // Switch to Rainbow Wave and add a custom key to verify adaptation + zero stale child widgets
    QVERIFY(studio.addKeyToLayout(chosen));
    auto *modeCombo = studio.colorModeCombo();
    QVERIFY(modeCombo != nullptr);
    const int rainbowIdx = modeCombo->findText(QStringLiteral("Rainbow Wave"));
    QVERIFY(rainbowIdx >= 0);
    modeCombo->setCurrentIndex(rainbowIdx);

    KeyCapButton *kpPlusBtn = studio.keyboardCanvas()->findKey(87);
    QVERIFY(kpPlusBtn != nullptr);
    QVERIFY(kpPlusBtn->isBorderKey());
    QVERIFY(kpPlusBtn->color().isValid());

    // Reloading presets must leave zero stale ghost KeyCapButton children in canvas
    QCOMPARE(studio.keyboardCanvas()->findChildren<KeyCapButton *>().size(),
             studio.keyboardCanvas()->layoutKeys().size());
    QVERIFY(studio.selectLayoutPreset(KeyboardLayoutStore::defaultPresetName(), false));
    QCOMPARE(studio.keyboardCanvas()->findChildren<KeyCapButton *>().size(),
             studio.keyboardCanvas()->layoutKeys().size());
}

void PerKeyLayoutTest::saveColorModeUpdatesEffectModeAndDeletingClearsIt() {
    PerKeyStudioDialog studio(nullptr, nullptr);
    QSignalSpy appliedSpy(&studio, &PerKeyStudioDialog::effectModeApplied);
    QSignalSpy listSpy(&studio, &PerKeyStudioDialog::effectModeListChanged);

    KeyCapButton *escBtn = studio.keyboardCanvas()->findKeyById(QStringLiteral("esc"));
    QVERIFY(escBtn != nullptr);
    escBtn->setColor(QColor(0, 240, 255));

    const QString customModeName = QStringLiteral("Studio Cyber Effect");
    QVERIFY(studio.saveColorModeAs(customModeName, true));
    QCOMPARE(appliedSpy.count(), 1);
    QCOMPARE(appliedSpy.takeFirst().at(0).toString(), customModeName);
    QCOMPARE(listSpy.count(), 1);
    QCOMPARE(KeyboardLayoutStore::activePerKeyEffectMode(), customModeName);
    QVERIFY(KeyboardLayoutStore::customColorModeNames().contains(customModeName));

    const QMap<int, QColor> resolved = KeyboardLayoutStore::resolveColorMode(
        customModeName, studio.keyboardCanvas()->layoutKeys());
    QCOMPARE(resolved.value(41), QColor(0, 240, 255));

    QVERIFY(studio.deleteCustomColorMode(customModeName, false));
    QCOMPARE(KeyboardLayoutStore::activePerKeyEffectMode(), QString());
    QVERIFY(!KeyboardLayoutStore::customColorModeNames().contains(customModeName));
}

void PerKeyLayoutTest::unrestrictedKeyDimensionsWorkForTinyAndLargeKeys() {
    PerKeyStudioDialog studio(nullptr, nullptr);
    studio.resize(1040, 760);
    studio.show();
    QApplication::processEvents();
    studio.setEditLayoutMode(true);

    KeyDefinition tinyDef;
    tinyDef.label = QStringLiteral("DOT");
    tinyDef.msiCode = 110;
    tinyDef.x = 15.25;
    tinyDef.y = 0.0;
    tinyDef.unitWidth = 0.15;
    tinyDef.unitHeight = 0.20;
    tinyDef.groupFlags = GroupNone;

    KeyDefinition hugeDef;
    hugeDef.label = QStringLiteral("LIGHTBAR");
    hugeDef.msiCode = 111;
    hugeDef.x = 0.0;
    hugeDef.y = 6.5;
    hugeDef.unitWidth = 18.0;
    hugeDef.unitHeight = 6.0;
    hugeDef.groupFlags = GroupNone;

    QVERIFY(studio.addKeyToLayout(tinyDef));
    QVERIFY(studio.addKeyToLayout(hugeDef));
    QApplication::processEvents();

    KeyCapButton *tinyBtn = studio.keyboardCanvas()->findKey(110);
    KeyCapButton *hugeBtn = studio.keyboardCanvas()->findKey(111);
    QVERIFY(tinyBtn != nullptr);
    QVERIFY(hugeBtn != nullptr);
    QCOMPARE(tinyBtn->unitWidth(), 0.15);
    QCOMPARE(tinyBtn->unitHeight(), 0.20);
    QVERIFY(tinyBtn->width() < 28 && tinyBtn->height() < 30);
    QCOMPARE(hugeBtn->unitWidth(), 18.0);
    QCOMPARE(hugeBtn->unitHeight(), 6.0);

    const QString presetName = QStringLiteral("Unrestricted Sizes Test");
    QVERIFY(studio.saveLayoutPresetAs(presetName));

    PerKeyStudioDialog reloaded(nullptr, nullptr);
    KeyCapButton *reloadedTiny = reloaded.keyboardCanvas()->findKey(110);
    KeyCapButton *reloadedHuge = reloaded.keyboardCanvas()->findKey(111);
    QVERIFY(reloadedTiny != nullptr);
    QVERIFY(reloadedHuge != nullptr);
    QCOMPARE(reloadedTiny->unitWidth(), 0.15);
    QCOMPARE(reloadedTiny->unitHeight(), 0.20);
    QCOMPARE(reloadedHuge->unitWidth(), 18.0);
    QCOMPARE(reloadedHuge->unitHeight(), 6.0);
}

void PerKeyLayoutTest::widthAndHeightShareEqualSquareUnit() {
    PerKeyStudioDialog studio(nullptr, nullptr);
    studio.resize(1120, 780);
    studio.show();
    QApplication::processEvents();

    KeyboardCanvasWidget *canvas = studio.keyboardCanvas();
    KeyCapButton *key1 = canvas->findKeyById(QStringLiteral("1"));
    QVERIFY(key1 != nullptr);
    QCOMPARE(key1->unitWidth(), 1.0);
    QCOMPARE(key1->unitHeight(), 1.0);
    QCOMPARE(key1->width(), key1->height());

    KeyDefinition sq2;
    sq2.label = QStringLiteral("SQ2");
    sq2.msiCode = 112;
    sq2.x = 16.0;
    sq2.y = 0.0;
    sq2.unitWidth = 2.0;
    sq2.unitHeight = 2.0;
    QVERIFY(studio.addKeyToLayout(sq2));
    QApplication::processEvents();

    KeyCapButton *sq2Btn = canvas->findKey(112);
    QVERIFY(sq2Btn != nullptr);
    QCOMPARE(sq2Btn->width(), sq2Btn->height());

    // Even in Edit mode on the Stealth preset, 1:1 square unit invariant holds
    studio.setEditLayoutMode(true);
    QVERIFY(studio.selectLayoutPreset(KeyboardLayoutStore::defaultPresetName(), false));
    QApplication::processEvents();
    KeyCapButton *sqEdit = canvas->findKeyById(QStringLiteral("q"));
    QVERIFY(sqEdit != nullptr);
    QCOMPARE(sqEdit->width(), sqEdit->height());
}

void PerKeyLayoutTest::uniformGapSeparatesAdjacentKeysEqually() {
    PerKeyStudioDialog studio(nullptr, nullptr);
    studio.resize(1120, 780);
    studio.show();
    QApplication::processEvents();

    KeyboardCanvasWidget *canvas = studio.keyboardCanvas();
    KeyCapButton *key1 = canvas->findKeyById(QStringLiteral("1"));
    KeyCapButton *key2 = canvas->findKeyById(QStringLiteral("2"));
    KeyCapButton *keyQ = canvas->findKeyById(QStringLiteral("q"));
    KeyCapButton *keyW = canvas->findKeyById(QStringLiteral("w"));
    QVERIFY(key1 && key2 && keyQ && keyW);

    const int horizGap12 = key2->x() - (key1->x() + key1->width());
    const int horizGapQW = keyW->x() - (keyQ->x() + keyQ->width());
    const int vertGap1Q = keyQ->y() - (key1->y() + key1->height());
    QVERIFY(horizGap12 >= 3);
    QVERIFY(std::abs(horizGap12 - horizGapQW) <= 1);
    QVERIFY(std::abs(horizGap12 - vertGap1Q) <= 1);

    // Changing gap in unified u updates both axes uniformly
    canvas->setKeyGap(0.20);
    QApplication::processEvents();
    const int widerHoriz = key2->x() - (key1->x() + key1->width());
    const int widerVert = keyQ->y() - (key1->y() + key1->height());
    QVERIFY(widerHoriz > horizGap12);
    QVERIFY(std::abs(widerHoriz - widerVert) <= 1);

    canvas->setKeyGap(0.0);
    QApplication::processEvents();
    QCOMPARE(key2->x() - (key1->x() + key1->width()), 0);
    QCOMPARE(keyQ->y() - (key1->y() + key1->height()), 0);
}

void PerKeyLayoutTest::vectorZoomScalesKeysGapsAndGridProportionally() {
    PerKeyStudioDialog studio(nullptr, nullptr);
    studio.resize(1120, 780);
    studio.show();
    studio.setEditLayoutMode(true);
    QApplication::processEvents();

    KeyboardCanvasWidget *canvas = studio.keyboardCanvas();
    KeyCapButton *key1 = canvas->findKeyById(QStringLiteral("1"));
    KeyCapButton *key2 = canvas->findKeyById(QStringLiteral("2"));
    QVERIFY(key1 && key2);

    const double baseUnitPx = canvas->unitPixels();
    const int baseKeyW = key1->width();
    const int baseGapPx = key2->x() - (key1->x() + key1->width());
    const QSize baseMinHint = canvas->minimumSizeHint();

    QSignalSpy zoomSpy(canvas, &KeyboardCanvasWidget::zoomChanged);
    canvas->setZoomFactor(2.0);
    QApplication::processEvents();

    QCOMPARE(zoomSpy.count(), 1);
    QCOMPARE(canvas->zoomFactor(), 2.0);
    QVERIFY(std::abs(canvas->unitPixels() - baseUnitPx * 2.0) < 1.5);
    QVERIFY(canvas->minimumSizeHint().width() > baseMinHint.width() * 1.6);

    // Keys, gaps, and square 1:1 proportions all scale vectorially by ~2x
    QCOMPARE(key1->width(), key1->height());
    QVERIFY(key1->width() >= baseKeyW * 2 - 2 && key1->width() <= baseKeyW * 2 + 2);
    const int zoomedGapPx = key2->x() - (key1->x() + key1->width());
    QVERIFY(zoomedGapPx >= baseGapPx * 2 - 2 && zoomedGapPx <= baseGapPx * 2 + 2);

    // Ctrl+Wheel zooms out vectorially and resetZoom returns cleanly to 1.0
    QWheelEvent wheelEvt(QPointF(canvas->width() * 0.5, canvas->height() * 0.5),
                         QPointF(canvas->mapToGlobal(QPoint(canvas->width() / 2, canvas->height() / 2))),
                         QPoint(), QPoint(0, -120), Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(canvas, &wheelEvt);
    QApplication::processEvents();
    QVERIFY(canvas->zoomFactor() < 2.0);

    canvas->resetZoom();
    QApplication::processEvents();
    QCOMPARE(canvas->zoomFactor(), 1.0);
}

void PerKeyLayoutTest::firmwarePacketsIncludeZeroHidReportId() {
    const QByteArray direct = KLC::Protocol::buildDirectPacket({}, QColor(10, 20, 30));
    QCOMPARE(direct.size(), 525);
    QCOMPARE(static_cast<uint8_t>(direct[0]), uint8_t(0x00));
    QCOMPARE(static_cast<uint8_t>(direct[1]), uint8_t(0x0C));

    const QByteArray fwColor = KLC::Protocol::buildFirmwareColorPacket(0x2A, {4}, QColor(10, 20, 30));
    QCOMPARE(fwColor.size(), 525);
    QCOMPARE(static_cast<uint8_t>(fwColor[0]), uint8_t(0x00));
    QCOMPARE(static_cast<uint8_t>(fwColor[1]), uint8_t(0x0E));
    QCOMPARE(static_cast<uint8_t>(fwColor[3]), uint8_t(0x2A));
    QCOMPARE(static_cast<uint8_t>(fwColor[5]), uint8_t(10));
    QCOMPARE(static_cast<uint8_t>(fwColor[6]), uint8_t(20));
    QCOMPARE(static_cast<uint8_t>(fwColor[7]), uint8_t(30));
    QCOMPARE(static_cast<uint8_t>(fwColor[16]), uint8_t(4));
    QCOMPARE(static_cast<uint8_t>(fwColor[523]), uint8_t(0x08));
    QCOMPARE(static_cast<uint8_t>(fwColor[524]), uint8_t(0x39));

    const QByteArray fwPerKey = KLC::Protocol::buildFirmwarePerKeyPacket(0x18, {41}, {{41, QColor(0, 240, 255)}}, QColor(0, 0, 0));
    QCOMPARE(fwPerKey.size(), 525);
    QCOMPARE(static_cast<uint8_t>(fwPerKey[0]), uint8_t(0x00));
    QCOMPARE(static_cast<uint8_t>(fwPerKey[1]), uint8_t(0x0E));
    QCOMPARE(static_cast<uint8_t>(fwPerKey[3]), uint8_t(0x18));
    QCOMPARE(static_cast<uint8_t>(fwPerKey[5]), uint8_t(0));
    QCOMPARE(static_cast<uint8_t>(fwPerKey[6]), uint8_t(240));
    QCOMPARE(static_cast<uint8_t>(fwPerKey[7]), uint8_t(255));
    QCOMPARE(static_cast<uint8_t>(fwPerKey[16]), uint8_t(41));
    QCOMPARE(static_cast<uint8_t>(fwPerKey[523]), uint8_t(0x08));
    QCOMPARE(static_cast<uint8_t>(fwPerKey[524]), uint8_t(0x39));

    const QByteArray commit = KLC::Protocol::buildCommitPacket();
    QCOMPARE(commit.size(), 65);
    QCOMPARE(static_cast<uint8_t>(commit[0]), uint8_t(0x00));
    QCOMPARE(static_cast<uint8_t>(commit[1]), uint8_t(0x09));
}

void PerKeyLayoutTest::ambientSamplerDownsamplesAndInterpolatesQuadrants() {
    ScreenSampler sampler;
    ScreenSampler::ColorGrid grid{};
    QVERIFY(!sampler.sampleGrid(grid));
    QVERIFY(!sampler.isActive());

    sampler.setRestoreToken(QStringLiteral("  tok_abc  "));
    QCOMPARE(sampler.restoreToken(), QStringLiteral("tok_abc"));

    QImage img(64, 32, QImage::Format_RGBA8888);
    for (int y = 0; y < img.height(); ++y) {
        for (int x = 0; x < img.width(); ++x) {
            QColor c;
            if (x < 32 && y < 16) c = QColor(255, 0, 0);
            else if (x >= 32 && y < 16) c = QColor(0, 255, 0);
            else if (x < 32 && y >= 16) c = QColor(0, 0, 255);
            else c = QColor(255, 255, 0);
            img.setPixelColor(x, y, c);
        }
    }

    const ScreenSampler::ColorGrid sampled = ScreenSampler::downsampleImage(img);
    const auto tl = ScreenSampler::sampleBilinear(sampled, 0.1, 0.1);
    const auto tr = ScreenSampler::sampleBilinear(sampled, 0.9, 0.1);
    const auto bl = ScreenSampler::sampleBilinear(sampled, 0.1, 0.9);
    const auto br = ScreenSampler::sampleBilinear(sampled, 0.9, 0.9);

    QVERIFY(tl[0] > 0.95f && tl[1] < 0.05f && tl[2] < 0.05f);
    QVERIFY(tr[0] < 0.05f && tr[1] > 0.95f && tr[2] < 0.05f);
    QVERIFY(bl[0] < 0.05f && bl[1] < 0.05f && bl[2] > 0.95f);
    QVERIFY(br[0] > 0.95f && br[1] > 0.95f && br[2] < 0.05f);

    // Half neutral dark gray + half saturated orange: chroma weighting keeps orange vibrant
    QImage mixed(64, 32, QImage::Format_RGBA8888);
    for (int y = 0; y < mixed.height(); ++y) {
        for (int x = 0; x < mixed.width(); ++x) {
            mixed.setPixelColor(x, y, (y % 2 == 0) ? QColor(35, 35, 35) : QColor(255, 130, 0));
        }
    }
    const auto mixedGrid = ScreenSampler::downsampleImage(mixed);
    const auto center = ScreenSampler::sampleBilinear(mixedGrid, 0.5, 0.5);
    QVERIFY(center[0] > 0.85f && center[1] > 0.40f && center[2] < 0.05f);
}

int main(int argc, char *argv[]) {
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);
    ThemeManager::captureSystemDefaults();

    int status = 0;
    ThemeManagerTest themeTest;
    status |= QTest::qExec(&themeTest, argc, argv);

    TitleBarTest titleBarTest;
    status |= QTest::qExec(&titleBarTest, argc, argv);

    StatusDialogTest statusDialogTest;
    status |= QTest::qExec(&statusDialogTest, argc, argv);

    WindowActionsTest windowActionsTest;
    status |= QTest::qExec(&windowActionsTest, argc, argv);

    PerKeyLayoutTest perKeyLayoutTest;
    status |= QTest::qExec(&perKeyLayoutTest, argc, argv);

    return status != 0 ? 1 : 0;
}

#include "test_ui_features.moc"
