#include "statusdialog.h"

#include <QClipboard>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

#include <utility>

namespace {

QString formatTemp(int tempC) {
    return tempC >= 0 ? QStringLiteral("%1 °C").arg(tempC) : QStringLiteral("—");
}

QString formatRpm(int rpm) {
    return rpm >= 0 ? QStringLiteral("%1 RPM").arg(rpm) : QStringLiteral("—");
}

QString formatMsiEc(const HardwareStatusSnapshot &snap) {
    if (!snap.msiEcLoaded) {
        return QStringLiteral("Not detected");
    }
    QStringList details;
    if (!snap.ecFirmwareVersion.trimmed().isEmpty()) {
        details << snap.ecFirmwareVersion.trimmed();
    }
    if (!snap.ecFirmwareReleaseDate.trimmed().isEmpty()) {
        details << snap.ecFirmwareReleaseDate.trimmed();
    }
    if (details.isEmpty()) {
        return QStringLiteral("Loaded");
    }
    return QStringLiteral("Loaded (%1)").arg(details.join(QStringLiteral(", ")));
}

QString formatThreads(const HardwareStatusSnapshot &snap) {
    if (snap.onlineThreads >= 0 && snap.totalThreads > 0) {
        return QStringLiteral("%1 / %2").arg(snap.onlineThreads).arg(snap.totalThreads);
    }
    return QStringLiteral("—");
}

QString formatProfile(const HardwareStatusSnapshot &snap) {
    return snap.activeProfileName.trimmed().isEmpty()
        ? QStringLiteral("—")
        : snap.activeProfileName.trimmed();
}

QString formatConfigPath(const HardwareStatusSnapshot &snap) {
    return snap.configPath.trimmed().isEmpty()
        ? QStringLiteral("—")
        : snap.configPath.trimmed();
}

} // namespace

StatusDialog::StatusDialog(std::function<HardwareStatusSnapshot()> provider, QWidget *parent)
    : QDialog(parent)
    , m_provider(std::move(provider)) {
    setWindowTitle(QStringLiteral("Hardware Status & About MSI-LX"));
    setMinimumWidth(520);
    setupUi();
    refreshStatus();
}

void StatusDialog::setupUi() {
    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(16, 16, 16, 16);
    rootLayout->setSpacing(12);

    // Header
    auto *headerLayout = new QHBoxLayout();
    headerLayout->setSpacing(10);

    m_titleLabel = new QLabel(QStringLiteral("MSI-LX"), this);
    QFont titleFont = m_titleLabel->font();
    titleFont.setPointSize(titleFont.pointSize() + 4);
    titleFont.setBold(true);
    m_titleLabel->setFont(titleFont);
    headerLayout->addWidget(m_titleLabel);

    auto *licenseBadge = new QLabel(QStringLiteral("GPL-3.0"), this);
    licenseBadge->setFrameShape(QFrame::StyledPanel);
    licenseBadge->setContentsMargins(8, 2, 8, 2);
    headerLayout->addWidget(licenseBadge);

    auto *devBadge = new QLabel(QStringLiteral("Under Active Development (Experimental)"), this);
    devBadge->setFrameShape(QFrame::StyledPanel);
    devBadge->setContentsMargins(8, 2, 8, 2);
    QFont badgeFont = devBadge->font();
    badgeFont.setBold(true);
    devBadge->setFont(badgeFont);
    headerLayout->addWidget(devBadge);

    headerLayout->addStretch();
    rootLayout->addLayout(headerLayout);

    // Hardware & Driver Status
    auto *statusGroup = new QGroupBox(QStringLiteral("Hardware & Driver Status"), this);
    auto *formLayout = new QFormLayout(statusGroup);
    formLayout->setContentsMargins(12, 12, 12, 12);
    formLayout->setSpacing(8);
    formLayout->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);

    auto makeValueLabel = [statusGroup]() {
        auto *lbl = new QLabel(QStringLiteral("—"), statusGroup);
        lbl->setTextInteractionFlags(Qt::TextSelectableByMouse);
        lbl->setWordWrap(true);
        return lbl;
    };

    m_msiEcValue = makeValueLabel();
    m_ecSysValue = makeValueLabel();
    m_helperValue = makeValueLabel();
    m_hidValue = makeValueLabel();
    m_hwmonValue = makeValueLabel();
    m_profileValue = makeValueLabel();
    m_tempsValue = makeValueLabel();
    m_fansValue = makeValueLabel();
    m_threadsValue = makeValueLabel();
    m_configPathValue = makeValueLabel();

    formLayout->addRow(QStringLiteral("msi-ec Module:"), m_msiEcValue);
    formLayout->addRow(QStringLiteral("ec_sys / EC Interface:"), m_ecSysValue);
    formLayout->addRow(QStringLiteral("msi-lx-helper D-Bus:"), m_helperValue);
    formLayout->addRow(QStringLiteral("SteelSeries HID (1038:1122):"), m_hidValue);
    formLayout->addRow(QStringLiteral("msi_wmi_platform hwmon:"), m_hwmonValue);
    formLayout->addRow(QStringLiteral("Active Profile:"), m_profileValue);
    formLayout->addRow(QStringLiteral("CPU / GPU Temperature:"), m_tempsValue);
    formLayout->addRow(QStringLiteral("Fan 1 / Fan 2 Speed:"), m_fansValue);
    formLayout->addRow(QStringLiteral("Active CPU Threads:"), m_threadsValue);
    formLayout->addRow(QStringLiteral("Config File:"), m_configPathValue);

    rootLayout->addWidget(statusGroup);

    // Development Notice & Disclaimer
    auto *disclaimerGroup = new QGroupBox(QStringLiteral("Development Notice & Disclaimer"), this);
    auto *disclaimerLayout = new QVBoxLayout(disclaimerGroup);
    disclaimerLayout->setContentsMargins(12, 12, 12, 12);

    auto *disclaimerLabel = new QLabel(
        QStringLiteral(
            "MSI-LX is currently under active development (experimental) and performs direct, "
            "privileged writes to low-level hardware interfaces (Embedded Controller registers, "
            "fan tables, CPU/RAPL power limits, GPU power/clock states, and SteelSeries USB HID packets).\n\n"
            "Use strictly at your own risk. If this software misbehaves, bricks an IC/controller/firmware, "
            "or causes your computer to malfunction or suffer hardware/data damage, the authors, "
            "maintainers, and contributors are not responsible or liable."),
        disclaimerGroup);
    disclaimerLabel->setWordWrap(true);
    disclaimerLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    disclaimerLayout->addWidget(disclaimerLabel);

    rootLayout->addWidget(disclaimerGroup);

    // Bottom bar
    auto *buttonLayout = new QHBoxLayout();
    buttonLayout->setSpacing(8);

    auto *refreshBtn = new QPushButton(QStringLiteral("Refresh"), this);
    auto *copyBtn = new QPushButton(QStringLiteral("Copy Summary"), this);
    auto *closeBtn = new QPushButton(QStringLiteral("Close"), this);
    closeBtn->setDefault(true);

    connect(refreshBtn, &QPushButton::clicked, this, &StatusDialog::refreshStatus);
    connect(copyBtn, &QPushButton::clicked, this, [this]() {
        if (QClipboard *clipboard = QGuiApplication::clipboard()) {
            clipboard->setText(formattedStatusSummary());
        }
    });
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);

    buttonLayout->addWidget(refreshBtn);
    buttonLayout->addWidget(copyBtn);
    buttonLayout->addStretch();
    buttonLayout->addWidget(closeBtn);

    rootLayout->addLayout(buttonLayout);
}

void StatusDialog::refreshStatus() {
    if (m_provider) {
        m_snapshot = m_provider();
    } else {
        m_snapshot = HardwareStatusSnapshot{};
    }
    applySnapshot(m_snapshot);
}

void StatusDialog::applySnapshot(const HardwareStatusSnapshot &snapshot) {
    const QString version = snapshot.appVersion.trimmed();
    m_titleLabel->setText(version.isEmpty()
        ? QStringLiteral("MSI-LX")
        : QStringLiteral("MSI-LX v%1").arg(version));

    m_msiEcValue->setText(formatMsiEc(snapshot));
    m_ecSysValue->setText(snapshot.ecSysLoaded
        ? QStringLiteral("Loaded")
        : QStringLiteral("Not detected"));
    m_helperValue->setText(snapshot.helperConnected
        ? QStringLiteral("Connected")
        : QStringLiteral("Unavailable"));
    m_hidValue->setText(snapshot.hidKeyboardConnected
        ? QStringLiteral("Connected")
        : QStringLiteral("Not detected"));
    m_hwmonValue->setText(snapshot.hwmonAvailable
        ? QStringLiteral("Available")
        : QStringLiteral("Unavailable"));
    m_profileValue->setText(formatProfile(snapshot));
    m_tempsValue->setText(QStringLiteral("CPU: %1  |  GPU: %2")
        .arg(formatTemp(snapshot.cpuTempC), formatTemp(snapshot.gpuTempC)));
    m_fansValue->setText(QStringLiteral("Fan 1: %1  |  Fan 2: %2")
        .arg(formatRpm(snapshot.fan1Rpm), formatRpm(snapshot.fan2Rpm)));
    m_threadsValue->setText(formatThreads(snapshot));
    m_configPathValue->setText(formatConfigPath(snapshot));
}

QString StatusDialog::formattedStatusSummary() const {
    const QString version = m_snapshot.appVersion.trimmed().isEmpty()
        ? QStringLiteral("Unavailable")
        : m_snapshot.appVersion.trimmed();

    QStringList lines;
    lines << QStringLiteral("MSI-LX v%1 (GPL-3.0 | Under Active Development)").arg(version);
    lines << QStringLiteral("msi-ec Module: %1").arg(formatMsiEc(m_snapshot));
    lines << QStringLiteral("ec_sys / EC Interface: %1")
                 .arg(m_snapshot.ecSysLoaded ? QStringLiteral("Loaded") : QStringLiteral("Not detected"));
    lines << QStringLiteral("msi-lx-helper D-Bus: %1")
                 .arg(m_snapshot.helperConnected ? QStringLiteral("Connected") : QStringLiteral("Unavailable"));
    lines << QStringLiteral("SteelSeries HID (1038:1122): %1")
                 .arg(m_snapshot.hidKeyboardConnected ? QStringLiteral("Connected") : QStringLiteral("Not detected"));
    lines << QStringLiteral("msi_wmi_platform hwmon: %1")
                 .arg(m_snapshot.hwmonAvailable ? QStringLiteral("Available") : QStringLiteral("Unavailable"));
    lines << QStringLiteral("Active Profile: %1").arg(formatProfile(m_snapshot));
    lines << QStringLiteral("CPU / GPU Temp: %1 / %2")
                 .arg(formatTemp(m_snapshot.cpuTempC), formatTemp(m_snapshot.gpuTempC));
    lines << QStringLiteral("Fan 1 / Fan 2: %1 / %2")
                 .arg(formatRpm(m_snapshot.fan1Rpm), formatRpm(m_snapshot.fan2Rpm));
    lines << QStringLiteral("Active CPU Threads: %1").arg(formatThreads(m_snapshot));
    lines << QStringLiteral("Config File: %1").arg(formatConfigPath(m_snapshot));
    return lines.join(QLatin1Char('\n'));
}
