#ifndef HELPER_H
#define HELPER_H

#include <QObject>
#include <QString>
#include <QByteArray>
#include <QtDBus/QDBusInterface>
#include <optional>
#include <cstdint>

using BYTE = unsigned char;

class Helper : public QObject {
  Q_OBJECT
public:
  Helper();

  bool isEcSysModuleLoaded();
  bool loadEcSysModule();
  bool updateData();
  void updateDataAsync();
  std::optional<int> getOptionalValue(int address) const;
  int getValue(int address) const;
  QByteArray getValues(int startAddress, int size) const;
  void putValue(int address, int value);
  void quit();

  bool setCpuCoreOnline(int cpuIndex, bool online);
  bool setCpuCoresMask(quint32 onlineMask);
  bool getCpuCoreOnline(int cpuIndex);
  bool setPowerLimits(int pl1Watts, int pl2Watts);
  bool setCpuGovernor(const QString &governor, bool turbo = true);
  bool setDgpuPciState(bool enable);
  bool setDgpuPciStateAdvanced(bool enable, int powerLimitWatts,
                               bool lockClocks);
  bool getDgpuPciState();

  QDBusInterface *getIface();
  QDBusInterface *iface = nullptr;

private:
  void printError(QDBusError const &error) const;
private slots:
  void callFinishedSlot(QDBusPendingCallWatcher *call);
};

#endif
