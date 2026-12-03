#include "powermonitor.h"
#include "helper.h"
#include <QDBusInterface>
#include <QFile>
#include <qdbusconnectioninterface.h>

PowerMonitor::PowerMonitor() {
    connectToUpower();
    queryChargerState();
}

bool PowerMonitor::connectToUpower() {
    if (isUPowerConnected) {
        return true;
    }

    auto bus = QDBusConnection::systemBus();

    if (!bus.interface()->isServiceRegistered("org.freedesktop.UPower")) {
        return false;
    }

    bool ok = bus.connect(
        "org.freedesktop.UPower",
        "/org/freedesktop/UPower/devices/DisplayDevice",
        "org.freedesktop.DBus.Properties",
        "PropertiesChanged",
        this,
        SLOT(onChargerStateChanged(QString,QVariantMap,QStringList))
    );
    isUPowerConnected = ok;
    return ok;
}

void PowerMonitor::queryChargerState() {
    if (isUPowerConnected) {
        QDBusInterface iface(
            "org.freedesktop.UPower",
            "/org/freedesktop/UPower/devices/DisplayDevice",
            "org.freedesktop.DBus.Properties",
            QDBusConnection::systemBus()
        );

        QDBusReply<QVariant> reply =
            iface.call("Get", "org.freedesktop.UPower.Device", "State");

        if (!reply.isValid()) {
            return;
        }

        uint state = reply.value().toUInt();
        bool connected = parseChargerState(state);

        emit currentChargerState(connected);
        emit acDcStateChanged(!connected);
    }
}

void PowerMonitor::onChargerStateChanged(
    const QString &interface,
    const QVariantMap &changedProps,
    const QStringList &invalidatedProps) {
    Q_UNUSED(invalidatedProps);

    if (interface != "org.freedesktop.UPower.Device")
        return;

    if (!changedProps.contains("State"))
        return;

    uint state = changedProps.value("State").toUInt();
    bool connected = parseChargerState(state);

    emit currentChargerState(connected);
    emit acDcStateChanged(!connected);

    if (autoDropPCores) {
        if (!connected) {
            saveAndOfflinePCores();
        } else {
            restorePCores();
        }
        emit pCoresStateChanged();
    }
}

void PowerMonitor::setAutoDropPCoresEnabled(bool enabled) {
    autoDropPCores = enabled;
}

static quint32 readOnlineCpuMask() {
    quint32 mask = 1U;
    QFile file("/sys/devices/system/cpu/online");
    if (file.open(QIODevice::ReadOnly)) {
        QString content = QString::fromUtf8(file.readAll()).trimmed();
        file.close();
        const QStringList parts = content.split(',', Qt::SkipEmptyParts);
        for (const QString &part : parts) {
            if (part.contains('-')) {
                const QStringList range = part.split('-');
                if (range.size() == 2) {
                    int start = range[0].toInt();
                    int end = range[1].toInt();
                    for (int c = start; c <= end && c < 32; ++c) mask |= (1U << c);
                }
            } else {
                int c = part.toInt();
                if (c >= 0 && c < 32) mask |= (1U << c);
            }
        }
    }
    return mask;
}

void PowerMonitor::saveAndOfflinePCores() {
    Helper helper;
    quint32 currentMask = readOnlineCpuMask();
    for (int i = 1; i <= 11; ++i) {
        savedPCoreStates[i] = (currentMask & (1U << i)) != 0;
    }
    quint32 targetMask = (currentMask & ~0x00000FFE) | 1U;
    helper.setCpuCoresMask(targetMask);
}

void PowerMonitor::restorePCores() {
    Helper helper;
    quint32 targetMask = readOnlineCpuMask();
    for (int i = 1; i <= 11; ++i) {
        if (savedPCoreStates.value(i, true)) {
            targetMask |= (1U << i);
        }
    }
    helper.setCpuCoresMask(targetMask);
}

bool PowerMonitor::parseChargerState(uint state) const {
    switch (state) {
        case 1:
        case 4:
        case 5:
            return true;

        case 2:
        case 3:
        case 6:
        default:
            return false;
    }
}
