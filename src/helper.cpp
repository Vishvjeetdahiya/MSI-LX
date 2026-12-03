#include "helper.h"
#include "helper/service.h"
#include "mainwindow.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusReply>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

#include <cstdio>

#define EC_SPACE_SIZE 256

QByteArray ecData;

Helper::Helper() : iface(nullptr) {
}

QDBusInterface *Helper::getIface() {
  if (!iface) {
    if (!QDBusConnection::systemBus().isConnected()) {
      return nullptr;
    }
    iface = new QDBusInterface(SERVICE_NAME, "/", INTERFACE_NAME,
                               QDBusConnection::systemBus(), this);
    if (iface) {
      iface->setTimeout(1500);
    }
  }
  return iface;
}

bool Helper::isEcSysModuleLoaded() {
  auto *i = getIface();
  if (!i) return false;
  if (QDBusReply<bool> reply = i->call("isEcSysModuleLoaded");
      reply.isValid())
    return reply.value();
  printError(i->lastError());
  return false;
}

bool Helper::loadEcSysModule() {
  auto *i = getIface();
  if (!i) return false;
  if (QDBusReply<bool> reply = i->call("loadEcSysModule"); reply.isValid())
    return reply.value();
  printError(i->lastError());
  return false;
}

bool Helper::updateData() {
  auto *i = getIface();
  if (!i) return false;
  if (QDBusReply<QByteArray> reply = i->call("getData");
      reply.isValid() && reply.value().size() == EC_SPACE_SIZE) {
    ecData = reply.value();
    return true;
  }
  printError(i->lastError());
  return false;
}

void Helper::updateDataAsync() {
  auto *i = getIface();
  if (!i) return;
  QDBusPendingCall async = i->asyncCall("getData");
  QDBusPendingCallWatcher const *watcher =
      new QDBusPendingCallWatcher(async, this);

  QObject::connect(watcher, SIGNAL(finished(QDBusPendingCallWatcher *)), this,
                   SLOT(callFinishedSlot(QDBusPendingCallWatcher *)));
}

void Helper::callFinishedSlot(QDBusPendingCallWatcher *call) {
  QDBusPendingReply<QByteArray> reply = *call;
  if (reply.isError()) {
    printError(reply.error());
    MainWindow::setUpdateDataError(true);
  } else {
    ecData = reply.value();
    MainWindow::setUpdateDataError(false);
  }
  call->deleteLater();
}

std::optional<int> Helper::getOptionalValue(int address) const {
  if (!ecData.isEmpty())
    return (BYTE)ecData[address];
  return std::nullopt;
}

int Helper::getValue(int address) const {
  return getOptionalValue(address).value_or(-1);
}

QByteArray Helper::getValues(int startAddress, int size) const {
  return ecData.mid(startAddress, size);
}

void Helper::putValue(int address, int value) {
  if (getValue(address) == value)
    return;
  auto *i = getIface();
  if (!i) return;
  i->call("putValue", address, value);
  printError(i->lastError());
}

void Helper::quit() {
  auto *i = getIface();
  if (!i) return;
  i->call("quit");
  printError(i->lastError());
}

bool Helper::setCpuCoreOnline(int cpuIndex, bool online) {
  auto *i = getIface();
  if (!i) return false;
  if (QDBusReply<bool> reply =
          i->call("setCpuCoreOnline", cpuIndex, online);
      reply.isValid())
    return reply.value();
  printError(i->lastError());
  return false;
}

bool Helper::setCpuCoresMask(quint32 onlineMask) {
  auto *i = getIface();
  if (i) {
    if (QDBusReply<bool> reply = i->call("setCpuCoresMask", onlineMask);
        reply.isValid())
      return reply.value();
    printError(i->lastError());
  }

  bool allOk = true;
  for (int idx = 1; idx <= 21; ++idx) {
    bool wantOnline = (onlineMask & (1u << idx)) != 0;
    if (!setCpuCoreOnline(idx, wantOnline)) {
      allOk = false;
    }
  }
  return allOk;
}

bool Helper::getCpuCoreOnline(int cpuIndex) {
  if (cpuIndex == 0)
    return true;
  auto *i = getIface();
  if (!i) return false;
  if (QDBusReply<bool> reply = i->call("getCpuCoreOnline", cpuIndex);
      reply.isValid())
    return reply.value();
  printError(i->lastError());
  return false;
}

bool Helper::setPowerLimits(int pl1Watts, int pl2Watts) {
  auto *i = getIface();
  if (!i) return false;
  if (QDBusReply<bool> reply =
          i->call("setPowerLimits", pl1Watts, pl2Watts);
      reply.isValid())
    return reply.value();
  printError(i->lastError());
  return false;
}

bool Helper::setCpuGovernor(const QString &governor, bool turbo) {
  auto *i = getIface();
  if (!i) return false;
  if (QDBusReply<bool> reply = i->call("setCpuGovernor", governor, turbo);
      reply.isValid())
    return reply.value();
  printError(i->lastError());
  return false;
}

bool Helper::setDgpuPciState(bool enable) {
  auto *i = getIface();
  if (!i) return false;
  if (QDBusReply<bool> reply = i->call("setDgpuPciState", enable);
      reply.isValid())
    return reply.value();
  printError(i->lastError());
  return false;
}

bool Helper::setDgpuPciStateAdvanced(bool enable, int powerLimitWatts,
                                     bool lockClocks) {
  auto *i = getIface();
  if (!i) return false;
  if (QDBusReply<bool> reply = i->call("setDgpuPciStateAdvanced", enable,
                                           powerLimitWatts, lockClocks);
      reply.isValid())
    return reply.value();
  printError(i->lastError());
  return false;
}

bool Helper::getDgpuPciState() {
  auto *i = getIface();
  if (!i) return false;
  if (QDBusReply<bool> reply = i->call("getDgpuPciState"); reply.isValid())
    return reply.value();
  printError(i->lastError());
  return false;
}

void Helper::printError(QDBusError const &error) const {
  if (error.isValid())
    fprintf(stderr, "Call failed: %s\n", qPrintable(error.message()));
}
