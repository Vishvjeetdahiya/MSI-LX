#ifndef STATUSDIALOG_H
#define STATUSDIALOG_H

#include <QDialog>
#include <QString>

#include <functional>

class QLabel;

struct HardwareStatusSnapshot {
    QString appVersion;
    bool msiEcLoaded = false;
    QString ecFirmwareVersion;
    QString ecFirmwareReleaseDate;
    bool ecSysLoaded = false;
    bool helperConnected = false;
    bool hidKeyboardConnected = false;
    bool hwmonAvailable = false;
    QString activeProfileName;
    int cpuTempC = -1;
    int gpuTempC = -1;
    int fan1Rpm = -1;
    int fan2Rpm = -1;
    int onlineThreads = -1;
    int totalThreads = 22;
    QString configPath;
};

class StatusDialog : public QDialog {
    Q_OBJECT

public:
    explicit StatusDialog(std::function<HardwareStatusSnapshot()> provider, QWidget *parent = nullptr);

    void refreshStatus();
    QString formattedStatusSummary() const;

private:
    void setupUi();
    void applySnapshot(const HardwareStatusSnapshot &snapshot);

    std::function<HardwareStatusSnapshot()> m_provider;
    HardwareStatusSnapshot m_snapshot;

    QLabel *m_titleLabel = nullptr;
    QLabel *m_msiEcValue = nullptr;
    QLabel *m_ecSysValue = nullptr;
    QLabel *m_helperValue = nullptr;
    QLabel *m_hidValue = nullptr;
    QLabel *m_hwmonValue = nullptr;
    QLabel *m_profileValue = nullptr;
    QLabel *m_tempsValue = nullptr;
    QLabel *m_fansValue = nullptr;
    QLabel *m_threadsValue = nullptr;
    QLabel *m_configPathValue = nullptr;
};

#endif // STATUSDIALOG_H
