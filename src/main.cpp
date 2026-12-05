#include "mainwindow.h"
#include "settings.h"
#include "thememanager.h"
#include <QApplication>
#include <QDBusConnectionInterface>

int main(int argc, char *argv[]) {
    const QString serviceName = "local.msilx.app";

    if (QDBusConnection::sessionBus().interface()->isServiceRegistered(serviceName)) {
        fprintf(stderr, "Another instance of the application is already running\n");
        return 0;
    }

    if (!QDBusConnection::sessionBus().registerService(serviceName)) {
        fprintf(stderr, "Failed to register D-Bus service\n");
        return 1;
    }

    QApplication a(argc, argv);
    QCoreApplication::setApplicationName("MSI-LX");
    Settings::migrateLegacySettings();
    ThemeManager::captureSystemDefaults();

    Settings settings;
    const AppTheme startupTheme = settings.isValueExist("Appearance/Theme")
        ? ThemeManager::fromString(settings.getValue("Appearance/Theme").toString())
        : AppTheme::System;
    ThemeManager::applyTheme(startupTheme);

    MainWindow w;
    w.show();

    return QApplication::exec();
}
