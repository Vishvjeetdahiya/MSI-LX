#include <QAction>
#include <QApplication>
#include <QGridLayout>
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

    return status != 0 ? 1 : 0;
}

#include "test_ui_features.moc"
