#ifndef POWERMONITOR_H
#define POWERMONITOR_H

#include <QObject>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVariantMap>

class PowerMonitor : public QObject {
    Q_OBJECT
public:
    PowerMonitor();

    bool connectToUpower();
    void queryChargerState();

    void setAutoDropPCoresEnabled(bool enabled);
    void saveAndOfflinePCores();
    void restorePCores();

private:
    bool parseChargerState(uint state) const;

    bool isUPowerConnected = false;
    bool autoDropPCores = false;
    QMap<int, bool> savedPCoreStates;

signals:
    void currentChargerState(bool isOnline);
    void acDcStateChanged(bool onBattery);
    void pCoresStateChanged();

private slots:
    void onChargerStateChanged(const QString &interface,
                               const QVariantMap &changedProps,
                               const QStringList &invalidatedProps);
};

#endif
