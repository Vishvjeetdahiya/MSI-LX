#ifndef HELPER_H
#define HELPER_H

#include "service.h"

#include <QObject>
#include <QString>
#include <QByteArray>
#include <QtDBus/QDBusAbstractAdaptor>
#include <QtDBus/QDBusVariant>
#include <cstdint>

using BYTE = unsigned char;

class Helper : public QDBusAbstractAdaptor {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", INTERFACE_NAME)
public:
  explicit Helper(QObject *obj) : QDBusAbstractAdaptor(obj) {}

signals:
  void aboutToQuit();

public slots:
  Q_NOREPLY void quit() const;
  [[nodiscard]] QByteArray getData() const;
  Q_NOREPLY void putValue(const int &address, const int &value) const;
  [[nodiscard]] bool isEcSysModuleLoaded() const;
  [[nodiscard]] bool loadEcSysModule() const;

  [[nodiscard]] bool setCpuCoreOnline(int cpuIndex, bool online) const;
  [[nodiscard]] bool setCpuCoresMask(quint32 onlineMask) const;
  [[nodiscard]] bool getCpuCoreOnline(int cpuIndex) const;
  [[nodiscard]] bool setPowerLimits(int pl1Watts, int pl2Watts) const;
  [[nodiscard]] bool setCpuGovernor(const QString &governor, bool turbo) const;
  [[nodiscard]] bool setDgpuPciState(bool enable) const;
  [[nodiscard]] bool setDgpuPciStateAdvanced(bool enable, int powerLimitWatts,
                                             bool lockClocks) const;
  [[nodiscard]] bool getDgpuPciState() const;
};

#endif
