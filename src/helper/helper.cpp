#include "helper.h"
#include "msi-ec.h"
#include "readwrite.h"
#include <cstdio>
#include <algorithm>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusError>
#include <QFile>
#include <QProcess>
#include <QTimer>

ReadWrite rw;

void Helper::quit() const {
  QTimer::singleShot(0, QCoreApplication::instance(), &QCoreApplication::quit);
}

QByteArray Helper::getData() const { return rw.readFromFile(); }

void Helper::putValue(const int &address, const int &value) const {
  if (value >= 0 && value <= 255)
    rw.writeToFile(address, value);
  else
    fprintf(stderr, "tried to input invalid value. Address: %d, value: %d\n",
            address, value);
}

bool Helper::isEcSysModuleLoaded() const {
  if (rw.isEcSys()) {
    return true;
  }
  if (rw.isAcpiEc()) {
    fprintf(stderr, "%s\n", qPrintable("The acpi_ec kernel module is loaded"));
    return true;
  }
  fprintf(stderr, "%s\n", qPrintable("The ec_sys kernel module is not loaded"));
  return false;
}

bool Helper::loadEcSysModule() const {
  fprintf(stderr, "%s\n",
          qPrintable("Trying to load the ec_sys kernel module"));
  auto *process = new QProcess();
  process->start("sh", QStringList()
                           << "-c"
                           << "/usr/sbin/modprobe ec_sys write_support=1 2>&1");
  process->waitForFinished(1000);
  if (QByteArray output = process->readAllStandardOutput(); output != "")
    fprintf(stderr, "%s", qPrintable(output));
  return isEcSysModuleLoaded();
}

bool Helper::setCpuCoreOnline(int cpuIndex, bool online) const {
  if (cpuIndex <= 0 || cpuIndex > 21) {
    return cpuIndex == 0 && online;
  }
  QString path = QString("/sys/devices/system/cpu/cpu%1/online").arg(cpuIndex);
  QFile file(path);
  if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    fprintf(stderr, "Failed to open %s for writing: %s\n", qPrintable(path),
            qPrintable(file.errorString()));
    return false;
  }
  QByteArray data = online ? "1\n" : "0\n";
  qint64 bytesWritten = file.write(data);
  file.close();
  return bytesWritten == data.size();
}

bool Helper::setCpuCoresMask(quint32 onlineMask) const {
  onlineMask |= 1U;

  for (int i = 1; i <= 21; ++i) {
    bool shouldBeOnline = (onlineMask & (1U << i)) != 0;
    QString path = QString("/sys/devices/system/cpu/cpu%1/online").arg(i);
    QFile file(path);
    if (file.open(QIODevice::ReadOnly)) {
      QByteArray current = file.readAll().trimmed();
      file.close();
      if ((current == "1") == shouldBeOnline) {
        continue;
      }
    }
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
      file.write(shouldBeOnline ? "1\n" : "0\n");
      file.close();
    }
  }
  return true;
}

bool Helper::getCpuCoreOnline(int cpuIndex) const {
  if (cpuIndex == 0)
    return true;
  if (cpuIndex < 0 || cpuIndex > 21)
    return false;
  QString path = QString("/sys/devices/system/cpu/cpu%1/online").arg(cpuIndex);
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    return QFile::exists(
        QString("/sys/devices/system/cpu/cpu%1").arg(cpuIndex));
  }
  QByteArray content = file.readAll().trimmed();
  file.close();
  return content == "1";
}

bool Helper::setPowerLimits(int pl1Watts, int pl2Watts) const {
  pl1Watts = std::clamp(pl1Watts, 10, 160);
  pl2Watts = std::clamp(pl2Watts, 15, 180);

  qulonglong pl1_uw = static_cast<qulonglong>(pl1Watts) * 1000000ULL;
  qulonglong pl2_uw = static_cast<qulonglong>(pl2Watts) * 1000000ULL;

  auto writeLimit = [](const QString &path, qulonglong val) -> bool {
    QFile file(path);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
      file.write(QString::number(val).toUtf8() + "\n");
      file.close();
      return true;
    }
    return false;
  };

  bool ok0 = writeLimit(
      "/sys/class/powercap/intel-rapl:0/constraint_0_power_limit_uw", pl1_uw);
  bool ok1 = writeLimit(
      "/sys/class/powercap/intel-rapl:0/constraint_1_power_limit_uw", pl2_uw);

  writeLimit(
      "/sys/class/powercap/intel-rapl-mmio:0/constraint_0_power_limit_uw",
      pl1_uw);
  writeLimit(
      "/sys/class/powercap/intel-rapl-mmio:0/constraint_1_power_limit_uw",
      pl2_uw);

  return ok0 || ok1;
}

bool Helper::setCpuGovernor(const QString &governor, bool turbo) const {
  QString epp = governor.trimmed().toLower();
  QString scalingGov = (epp == "performance") ? "performance" : "powersave";

  for (int i = 0; i < 22; ++i) {
    QString govPath =
        QString("/sys/devices/system/cpu/cpu%1/cpufreq/scaling_governor")
            .arg(i);
    QFile govFile(govPath);
    if (govFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
      govFile.write(scalingGov.toUtf8() + "\n");
      govFile.close();
    }

    QString eppPath = QString("/sys/devices/system/cpu/cpu%1/cpufreq/"
                              "energy_performance_preference")
                          .arg(i);
    QFile eppFile(eppPath);
    if (eppFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
      eppFile.write(epp.toUtf8() + "\n");
      eppFile.close();
    }
  }

  QFile turboFile("/sys/devices/system/cpu/intel_pstate/no_turbo");
  if (turboFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    turboFile.write(turbo ? "0\n" : "1\n");
    turboFile.close();
  }

  return true;
}

bool Helper::setDgpuPciState(bool enable) const {
  return setDgpuPciStateAdvanced(enable, enable ? 60 : 40, false);
}

bool Helper::setDgpuPciStateAdvanced(bool enable, int powerLimitWatts,
                                     bool lockClocks) const {
  Q_UNUSED(enable);
  if (!lockClocks) {
    QProcess::execute("nvidia-smi", QStringList() << "-rgc");
  }

  int safeWatts = std::max(powerLimitWatts, 40);
  QProcess::execute("nvidia-smi", QStringList() << "-pl" << QString::number(safeWatts));

  if (lockClocks) {
    QProcess::execute("nvidia-smi", QStringList() << "-lgc" << "1650,2100");
  }

  QFile pmFile("/sys/bus/pci/devices/0000:01:00.0/power/control");
  if (pmFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    pmFile.write(lockClocks ? "on\n" : "auto\n");
    pmFile.close();
  }
  return true;
}

bool Helper::getDgpuPciState() const {
  QFile file("/sys/bus/pci/devices/0000:01:00.0/power/runtime_status");
  if (file.open(QIODevice::ReadOnly)) {
    QByteArray status = file.readAll().trimmed();
    file.close();
    return status != "suspended";
  }
  return QFile::exists("/sys/bus/pci/devices/0000:01:00.0");
}

int main(int argc, char *argv[]) {
  QCoreApplication a(argc, argv);

  QObject obj;
  auto *helper = new Helper(&obj);
  QObject::connect(&a, &QCoreApplication::aboutToQuit, helper,
                   &Helper::aboutToQuit);
  helper->setProperty("value", "initial value");
  QDBusConnection::systemBus().registerObject("/", &obj);

  QObject objMsiEc;
  new MsiEc(&objMsiEc);
  QDBusConnection::systemBus().registerObject("/msi_ec", &objMsiEc);

  if (!QDBusConnection::systemBus().registerService(SERVICE_NAME)) {
    fprintf(stderr, "%s\n",
            qPrintable(QDBusConnection::systemBus().lastError().message()));
    exit(1);
  }

  return QCoreApplication::exec();
}
