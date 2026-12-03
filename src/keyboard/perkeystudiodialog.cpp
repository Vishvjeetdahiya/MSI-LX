#include "perkeystudiodialog.h"
#include "klc_controller.h"
#include "settings.h"

#include <QPainter>
#include <QPen>
#include <QBrush>
#include <QColorDialog>
#include <QInputDialog>
#include <QMessageBox>
#include <QSettings>
#include <QJsonDocument>
#include <QJsonObject>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QGroupBox>
#include <QFont>

const QStringList PerKeyStudioDialog::PRESET_NAMES = {
    "Default Violet",
    "Alternating Red & Blue",
    "Red Border - Blue Core",
    "Blue Border - Red Core",
    "Dual Wave: Red & Blue",
    "Crossfire: Red & Blue",
    "Fire & Magma",
    "Rainbow Wave",
    "Neon Cyberpunk Sunset",
    "Emerald & Gold Luxury",
    "Midnight Purple & Cyan",
    "Tokyo Drift Neon",
    "Vampire Blood & Obsidian",
    "Sunset Horizon Gradient",
    "Ocean Abyss Gradient",
    "Pastel Candy Dream",
    "Solar Flare & Amber",
    "Interstellar Cosmic Wave",
    "Matrix Code Reloaded"
};

KeyCapButton::KeyCapButton(const KeyDefinition &def, QWidget *parent)
    : QWidget(parent), m_def(def)
{
    setMinimumHeight(44);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setAttribute(Qt::WA_Hover, true);
    setCursor(Qt::PointingHandCursor);
    setToolTip(QString("%1 (MSI: %2)").arg(m_def.label, QString::number(m_def.msiCode)));
}

void KeyCapButton::setColor(const QColor &color) {
    if (m_color != color) {
        m_color = color;
        update();
    }
}

void KeyCapButton::setSelected(bool selected) {
    if (m_selected != selected) {
        m_selected = selected;
        update();
    }
}

bool KeyCapButton::isBorderKey() const {
    if (m_def.row == 0 || m_def.row == 5) return true;
    if (m_def.column == 0) return true;
    if (m_def.row == 1 && m_def.column >= 13) return true;
    if (m_def.row == 2 && m_def.column >= 13) return true;
    if (m_def.row == 3 && m_def.column >= 12) return true;
    if (m_def.row == 4 && m_def.column >= 11) return true;
    return false;
}

void KeyCapButton::enterEvent(QEnterEvent *event) {
    Q_UNUSED(event);
    m_hovered = true;
    update();
}

void KeyCapButton::leaveEvent(QEvent *event) {
    Q_UNUSED(event);
    m_hovered = false;
    update();
}

void KeyCapButton::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        emit clicked(this, event->modifiers());
    }
}

void KeyCapButton::paintEvent(QPaintEvent *event) {
    Q_UNUSED(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    QRectF r = rect().adjusted(1, 1, -1, -1);
    qreal radius = 4.0;

    QColor bgColor;
    if (m_selected) {
        bgColor = QColor(48, 48, 48);
    } else if (m_hovered) {
        bgColor = QColor(38, 38, 38);
    } else {
        bgColor = QColor(25, 25, 25);
    }

    p.setBrush(bgColor);
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(r, radius, radius);

    if (m_color.isValid() && (m_color.red() > 10 || m_color.green() > 10 || m_color.blue() > 10)) {
        QColor glowColor(m_color.red(), m_color.green(), m_color.blue(), m_selected ? 60 : 35);
        QLinearGradient glowGrad(0, r.bottom() - 18, 0, r.bottom());
        glowGrad.setColorAt(0.0, QColor(m_color.red(), m_color.green(), m_color.blue(), 0));
        glowGrad.setColorAt(1.0, glowColor);
        p.setBrush(glowGrad);
        p.drawRoundedRect(r, radius, radius);
    }

    if (m_selected) {
        p.setPen(QPen(QColor(255, 255, 255), 2.0));
    } else if (m_hovered) {
        p.setPen(QPen(QColor(160, 160, 160), 1.0));
    } else {
        p.setPen(QPen(QColor(60, 60, 60), 1.0));
    }
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(r, radius, radius);

    QFont f = p.font();
    f.setBold(true);
    if (m_def.label.length() > 5) {
        f.setPointSize(7);
    } else if (m_def.label.length() > 3) {
        f.setPointSize(8);
    } else {
        f.setPointSize(9);
    }
    p.setFont(f);
    p.setPen(QColor(255, 255, 255));

    QRectF textRect = r.adjusted(2, 2, -2, -8);
    p.drawText(textRect, Qt::AlignCenter, m_def.label);

    QRectF ledBar(r.left() + 4, r.bottom() - 5, r.width() - 8, 3.0);
    p.setBrush(m_color.isValid() ? m_color : QColor(0, 0, 0));
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(ledBar, 1.5, 1.5);
}

KeyboardCanvasWidget::KeyboardCanvasWidget(QWidget *parent)
    : QWidget(parent)
{
    buildKeyboardLayout();
}

KeyCapButton *KeyboardCanvasWidget::findKey(int msiCode) const {
    for (auto *key : m_keys) {
        if (key->msiCode() == msiCode) return key;
    }
    return nullptr;
}

void KeyboardCanvasWidget::buildKeyboardLayout() {
    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(12, 12, 12, 12);
    mainLayout->setSpacing(5);

    const std::vector<KeyDefinition> row0 = {
        {"esc", "ESC", 41, 1.0, GroupFunction, 0},
        {"f1", "F1", 58, 1.0, GroupFunction, 1},
        {"f2", "F2", 59, 1.0, GroupFunction, 2},
        {"f3", "F3", 60, 1.0, GroupFunction, 3},
        {"f4", "F4", 61, 1.0, GroupFunction, 4},
        {"f5", "F5", 62, 1.0, GroupFunction, 5},
        {"f6", "F6", 63, 1.0, GroupFunction, 6},
        {"f7", "F7", 64, 1.0, GroupFunction, 7},
        {"f8", "F8", 65, 1.0, GroupFunction, 8},
        {"f9", "F9", 66, 1.0, GroupFunction, 9},
        {"f10", "F10", 67, 1.0, GroupFunction, 10},
        {"f11", "F11", 68, 1.0, GroupFunction, 11},
        {"f12", "F12", 69, 1.0, GroupFunction, 12},
        {"prtsc", "PRTSC", 70, 1.0, GroupNav, 13},
        {"scrlk", "SCRLK", 71, 1.0, GroupNav, 14},
        {"del", "DEL", 76, 1.0, GroupNav, 15},
        {"pgup", "PGUP", 75, 1.0, GroupNav, 16},
        {"pgdn", "PGDN", 78, 1.0, GroupNav, 17},
        {"power", "PWR", 102, 1.0, GroupPower, 18}
    };

    const std::vector<KeyDefinition> row1 = {
        {"grave", "~ `", 53, 1.0, GroupNumber, 0},
        {"1", "1", 30, 1.0, GroupNumber, 1},
        {"2", "2", 31, 1.0, GroupNumber, 2},
        {"3", "3", 32, 1.0, GroupNumber, 3},
        {"4", "4", 33, 1.0, GroupNumber, 4},
        {"5", "5", 34, 1.0, GroupNumber, 5},
        {"6", "6", 35, 1.0, GroupNumber, 6},
        {"7", "7", 36, 1.0, GroupNumber, 7},
        {"8", "8", 37, 1.0, GroupNumber, 8},
        {"9", "9", 38, 1.0, GroupNumber, 9},
        {"0", "0", 39, 1.0, GroupNumber, 10},
        {"minus", "-", 45, 1.0, GroupNumber, 11},
        {"equal", "=", 46, 1.0, GroupNumber, 12},
        {"backspace", "BACKSPACE", 42, 2.0, GroupModifier, 13}
    };

    const std::vector<KeyDefinition> row2 = {
        {"tab", "TAB", 43, 1.5, GroupModifier, 0},
        {"q", "Q", 20, 1.0, GroupAlpha, 1},
        {"w", "W", 26, 1.0, GroupAlpha | GroupWasd, 2},
        {"e", "E", 8, 1.0, GroupAlpha, 3},
        {"r", "R", 21, 1.0, GroupAlpha, 4},
        {"t", "T", 23, 1.0, GroupAlpha, 5},
        {"y", "Y", 28, 1.0, GroupAlpha, 6},
        {"u", "U", 24, 1.0, GroupAlpha, 7},
        {"i", "I", 12, 1.0, GroupAlpha, 8},
        {"o", "O", 18, 1.0, GroupAlpha, 9},
        {"p", "P", 19, 1.0, GroupAlpha, 10},
        {"lbracket", "[", 47, 1.0, GroupAlpha, 11},
        {"rbracket", "]", 48, 1.0, GroupAlpha, 12},
        {"backslash", "\\", 49, 1.5, GroupAlpha, 13}
    };

    const std::vector<KeyDefinition> row3 = {
        {"caps", "CAPS", 57, 1.75, GroupModifier, 0},
        {"a", "A", 4, 1.0, GroupAlpha | GroupWasd, 1},
        {"s", "S", 22, 1.0, GroupAlpha | GroupWasd, 2},
        {"d", "D", 7, 1.0, GroupAlpha | GroupWasd, 3},
        {"f", "F", 9, 1.0, GroupAlpha, 4},
        {"g", "G", 10, 1.0, GroupAlpha, 5},
        {"h", "H", 11, 1.0, GroupAlpha, 6},
        {"j", "J", 13, 1.0, GroupAlpha, 7},
        {"k", "K", 14, 1.0, GroupAlpha, 8},
        {"l", "L", 15, 1.0, GroupAlpha, 9},
        {"semicolon", ";", 51, 1.0, GroupAlpha, 10},
        {"apostrophe", "'", 52, 1.0, GroupAlpha, 11},
        {"enter", "ENTER", 40, 2.25, GroupModifier, 12}
    };

    const std::vector<KeyDefinition> row4 = {
        {"lshift", "SHIFT", 225, 2.25, GroupModifier, 0},
        {"z", "Z", 29, 1.0, GroupAlpha, 1},
        {"x", "X", 27, 1.0, GroupAlpha, 2},
        {"c", "C", 6, 1.0, GroupAlpha, 3},
        {"v", "V", 25, 1.0, GroupAlpha, 4},
        {"b", "B", 5, 1.0, GroupAlpha, 5},
        {"n", "N", 17, 1.0, GroupAlpha, 6},
        {"m", "M", 16, 1.0, GroupAlpha, 7},
        {"comma", ",", 54, 1.0, GroupAlpha, 8},
        {"period", ".", 55, 1.0, GroupAlpha, 9},
        {"slash", "/", 56, 1.0, GroupAlpha, 10},
        {"rshift", "SHIFT", 229, 1.75, GroupModifier, 11},
        {"up", "▲", 82, 1.0, GroupArrow, 12}
    };

    const std::vector<KeyDefinition> row5 = {
        {"lctrl", "CTRL", 224, 1.25, GroupModifier, 0},
        {"lwin", "WIN", 227, 1.25, GroupModifier, 1},
        {"lalt", "ALT", 226, 1.25, GroupModifier, 2},
        {"space", "SPACE", 44, 5.25, GroupModifier, 3},
        {"ralt", "ALT", 230, 1.25, GroupModifier, 4},
        {"fn", "FN", 240, 1.0, GroupModifier, 5},
        {"copilot", "COPILOT", 228, 1.0, GroupModifier, 6},
        {"left", "◄", 80, 1.0, GroupArrow, 7},
        {"down", "▼", 81, 1.0, GroupArrow, 8},
        {"right", "►", 79, 1.0, GroupArrow, 9}
    };

    const std::vector<std::vector<KeyDefinition>> allRows = {row0, row1, row2, row3, row4, row5};

    for (size_t r = 0; r < allRows.size(); ++r) {
        auto *rowLayout = new QHBoxLayout();
        rowLayout->setContentsMargins(0, 0, 0, 0);
        rowLayout->setSpacing(4);

        for (auto def : allRows[r]) {
            def.row = static_cast<int>(r);
            auto *btn = new KeyCapButton(def, this);
            m_keys.append(btn);

            connect(btn, &KeyCapButton::clicked, this, [this](KeyCapButton *b, Qt::KeyboardModifiers mods) {
                Q_UNUSED(mods);
                b->setSelected(!b->isSelected());
                emit keySelectionChanged();
            });

            int stretch = static_cast<int>(def.unitWidth * 100);
            rowLayout->addWidget(btn, stretch);
        }

        mainLayout->addLayout(rowLayout);
    }
}

void KeyboardCanvasWidget::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        m_isDragging = true;
    }
}

void KeyboardCanvasWidget::mouseMoveEvent(QMouseEvent *event) {
    if (m_isDragging && (event->buttons() & Qt::LeftButton)) {
        QWidget *child = childAt(event->pos());
        auto *btn = qobject_cast<KeyCapButton *>(child);
        if (btn && !btn->isSelected()) {
            btn->setSelected(true);
            emit keySelectionChanged();
        }
    }
}

void KeyboardCanvasWidget::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        m_isDragging = false;
    }
}

PerKeyStudioDialog::PerKeyStudioDialog(QWidget *parent, KlcController *controller)
    : QDialog(parent), m_controller(controller)
{
    setWindowTitle(tr("Per-Key RGB Studio"));
    setMinimumSize(960, 680);
    setStyleSheet("QDialog { color: #FFFFFF; }"
                  "QLabel { color: #FFFFFF; }"
                  "QGroupBox { font-weight: bold; margin-top: 10px; padding-top: 10px; }"
                  "QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px; color: #FFFFFF; }"
                  "QPushButton { color: #FFFFFF; padding: 5px 12px; }"
                  "QComboBox { color: #FFFFFF; padding: 4px 8px; }"
                  "QCheckBox { color: #FFFFFF; }");

    setupUi();
    loadProfiles();

    if (m_controller) {
        setCurrentColor(m_controller->getPrimaryColor());
    } else {
        setCurrentColor(QColor(245, 39, 197));
    }
}

PerKeyStudioDialog::~PerKeyStudioDialog() = default;

void PerKeyStudioDialog::setupUi() {
    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(16, 16, 16, 16);
    rootLayout->setSpacing(12);

    auto *topBarLayout = new QHBoxLayout();

    auto *titleLabel = new QLabel(tr("Per-Key RGB Studio"), this);
    titleLabel->setStyleSheet("font-size: 16px; font-weight: bold; color: #FFFFFF;");
    topBarLayout->addWidget(titleLabel);

    topBarLayout->addSpacing(20);

    auto *modeLabel = new QLabel(tr("Active Mode:"), this);
    modeLabel->setStyleSheet("font-weight: bold; color: #FFFFFF;");
    topBarLayout->addWidget(modeLabel);

    m_modeCombo = new QComboBox(this);
    m_modeCombo->setMinimumWidth(220);
    for (const auto &name : PRESET_NAMES) {
        m_modeCombo->addItem(name);
    }
    connect(m_modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &PerKeyStudioDialog::onModeChanged);
    topBarLayout->addWidget(m_modeCombo);

    m_newModeBtn = new QPushButton(tr("New Mode"), this);
    connect(m_newModeBtn, &QPushButton::clicked, this, &PerKeyStudioDialog::onNewModeClicked);
    topBarLayout->addWidget(m_newModeBtn);

    m_saveModeBtn = new QPushButton(tr("Save Mode"), this);
    connect(m_saveModeBtn, &QPushButton::clicked, this, &PerKeyStudioDialog::onSaveModeClicked);
    topBarLayout->addWidget(m_saveModeBtn);

    m_deleteModeBtn = new QPushButton(tr("Delete Mode"), this);
    connect(m_deleteModeBtn, &QPushButton::clicked, this, &PerKeyStudioDialog::onDeleteModeClicked);
    topBarLayout->addWidget(m_deleteModeBtn);

    topBarLayout->addStretch();
    rootLayout->addLayout(topBarLayout);

    auto *keyboardBox = new QGroupBox(tr("Physical Keyboard Layout (Click keys to select or drag across keys)"), this);
    auto *kbLayout = new QVBoxLayout(keyboardBox);
    kbLayout->setContentsMargins(8, 12, 8, 8);

    m_keyboardCanvas = new KeyboardCanvasWidget(keyboardBox);
    connect(m_keyboardCanvas, &KeyboardCanvasWidget::keySelectionChanged, this, &PerKeyStudioDialog::updateSelectionCountLabel);
    kbLayout->addWidget(m_keyboardCanvas);

    rootLayout->addWidget(keyboardBox);

    auto *selectionLayout = new QHBoxLayout();

    auto *selLabel = new QLabel(tr("Selection:"), this);
    selLabel->setStyleSheet("font-weight: bold; color: #FFFFFF;");
    selectionLayout->addWidget(selLabel);

    auto *selAllBtn = new QPushButton(tr("All"), this);
    connect(selAllBtn, &QPushButton::clicked, this, &PerKeyStudioDialog::onSelectAllClicked);
    selectionLayout->addWidget(selAllBtn);

    auto *selNoneBtn = new QPushButton(tr("None"), this);
    connect(selNoneBtn, &QPushButton::clicked, this, &PerKeyStudioDialog::onClearSelectionClicked);
    selectionLayout->addWidget(selNoneBtn);

    auto *selInvertBtn = new QPushButton(tr("Invert"), this);
    connect(selInvertBtn, &QPushButton::clicked, this, &PerKeyStudioDialog::onInvertSelectionClicked);
    selectionLayout->addWidget(selInvertBtn);

    selectionLayout->addSpacing(10);

    auto *selWasdBtn = new QPushButton(tr("WASD"), this);
    connect(selWasdBtn, &QPushButton::clicked, this, [this]() { onSelectGroupClicked(GroupWasd); });
    selectionLayout->addWidget(selWasdBtn);

    auto *selArrowsBtn = new QPushButton(tr("Arrows"), this);
    connect(selArrowsBtn, &QPushButton::clicked, this, [this]() { onSelectGroupClicked(GroupArrow); });
    selectionLayout->addWidget(selArrowsBtn);

    auto *selFkeysBtn = new QPushButton(tr("F1-F12"), this);
    connect(selFkeysBtn, &QPushButton::clicked, this, [this]() { onSelectGroupClicked(GroupFunction); });
    selectionLayout->addWidget(selFkeysBtn);

    auto *selNumbersBtn = new QPushButton(tr("Numbers"), this);
    connect(selNumbersBtn, &QPushButton::clicked, this, [this]() { onSelectGroupClicked(GroupNumber); });
    selectionLayout->addWidget(selNumbersBtn);

    auto *selAlphaBtn = new QPushButton(tr("Alpha"), this);
    connect(selAlphaBtn, &QPushButton::clicked, this, [this]() { onSelectGroupClicked(GroupAlpha); });
    selectionLayout->addWidget(selAlphaBtn);

    auto *selModsBtn = new QPushButton(tr("Modifiers"), this);
    connect(selModsBtn, &QPushButton::clicked, this, [this]() { onSelectGroupClicked(GroupModifier); });
    selectionLayout->addWidget(selModsBtn);

    auto *selPowerBtn = new QPushButton(tr("Power"), this);
    connect(selPowerBtn, &QPushButton::clicked, this, [this]() { onSelectGroupClicked(GroupPower); });
    selectionLayout->addWidget(selPowerBtn);

    selectionLayout->addSpacing(15);
    m_selectionCountLabel = new QLabel(tr("0 keys selected"), this);
    m_selectionCountLabel->setStyleSheet("font-weight: bold; color: #FFFFFF;");
    selectionLayout->addWidget(m_selectionCountLabel);

    selectionLayout->addStretch();
    rootLayout->addLayout(selectionLayout);

    setupColorPalette();

    auto *bottomBarLayout = new QHBoxLayout();

    m_livePreviewCheck = new QCheckBox(tr("Live Hardware Preview"), this);
    m_livePreviewCheck->setChecked(true);
    connect(m_livePreviewCheck, &QCheckBox::toggled, this, &PerKeyStudioDialog::onLivePreviewToggled);
    bottomBarLayout->addWidget(m_livePreviewCheck);

    bottomBarLayout->addSpacing(20);
    m_statusLabel = new QLabel(this);
    m_statusLabel->setStyleSheet("font-weight: bold; color: #FFFFFF;");
    bottomBarLayout->addWidget(m_statusLabel);

    bottomBarLayout->addStretch();

    auto *applyFirmwareBtn = new QPushButton(tr("Apply to Keyboard (Firmware - 0% CPU)"), this);
    applyFirmwareBtn->setStyleSheet("font-weight: bold; color: #FFFFFF; padding: 7px 18px;");
    connect(applyFirmwareBtn, &QPushButton::clicked, this, &PerKeyStudioDialog::onApplyFirmwareClicked);
    bottomBarLayout->addWidget(applyFirmwareBtn);

    auto *closeBtn = new QPushButton(tr("Close"), this);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    bottomBarLayout->addWidget(closeBtn);

    rootLayout->addLayout(bottomBarLayout);
}

void PerKeyStudioDialog::setupColorPalette() {
    auto *paletteBox = new QGroupBox(tr("Color Tools & Swatches (Click any swatch to paint selected keys)"), this);
    auto *pLayout = new QHBoxLayout(paletteBox);
    pLayout->setContentsMargins(10, 10, 10, 10);
    pLayout->setSpacing(8);

    m_currentColorChip = new QLabel(this);
    m_currentColorChip->setFixedSize(36, 26);
    m_currentColorChip->setStyleSheet("background-color: #ED2788; border: 1px solid #FFFFFF; border-radius: 4px;");
    pLayout->addWidget(m_currentColorChip);

    m_currentColorHex = new QLabel("#ED2788", this);
    m_currentColorHex->setStyleSheet("font-weight: bold; color: #FFFFFF; min-width: 60px;");
    pLayout->addWidget(m_currentColorHex);

    auto *pickBtn = new QPushButton(tr("Custom..."), this);
    connect(pickBtn, &QPushButton::clicked, this, &PerKeyStudioDialog::onPickCustomColorClicked);
    pLayout->addWidget(pickBtn);

    pLayout->addSpacing(8);

    const struct SwatchDef {
        const char *hex;
        const char *name;
    } swatches[] = {
        {"#ED2788", "Magenta-Red (237,39,136)"},
        {"#0F479F", "Sapphire Blue (15,71,159)"},
        {"#FF1E56", "Red"},
        {"#FF5E00", "Orange"},
        {"#FFD700", "Gold"},
        {"#00FF66", "Lime"},
        {"#10B981", "Emerald"},
        {"#00F0FF", "Cyan"},
        {"#0099FF", "Sky Blue"},
        {"#3B82F6", "Blue"},
        {"#8B5CF6", "Violet"},
        {"#F527C5", "Hot Pink"},
        {"#EDA3FF", "Pastel Pink"},
        {"#FFFFFF", "White"},
        {"#000000", "Off / Black"}
    };

    for (const auto &sw : swatches) {
        auto *swBtn = new QPushButton(this);
        swBtn->setFixedSize(26, 26);
        swBtn->setToolTip(QString("%1 (%2)").arg(sw.name, sw.hex));
        swBtn->setStyleSheet(QString("background-color: %1; border: 1px solid #555; border-radius: 4px;").arg(sw.hex));
        QColor col(sw.hex);
        connect(swBtn, &QPushButton::clicked, this, [this, col]() {
            onPaletteColorClicked(col);
        });
        pLayout->addWidget(swBtn);
    }

    pLayout->addSpacing(12);

    auto *paintSelectedBtn = new QPushButton(tr("Paint Selected"), this);
    paintSelectedBtn->setStyleSheet("font-weight: bold; color: #FFFFFF;");
    connect(paintSelectedBtn, &QPushButton::clicked, this, &PerKeyStudioDialog::onPaintSelectedClicked);
    pLayout->addWidget(paintSelectedBtn);

    auto *fillAllBtn = new QPushButton(tr("Fill All Keys"), this);
    connect(fillAllBtn, &QPushButton::clicked, this, &PerKeyStudioDialog::onFillAllClicked);
    pLayout->addWidget(fillAllBtn);

    pLayout->addStretch();

    auto *rootLayout = qobject_cast<QVBoxLayout *>(layout());
    if (rootLayout) {
        rootLayout->addWidget(paletteBox);
    }
}

void PerKeyStudioDialog::setCurrentColor(const QColor &color) {
    if (!color.isValid()) return;
    m_currentColor = color;
    QString hex = color.name(QColor::HexRgb).toUpper();
    m_currentColorChip->setStyleSheet(QString("background-color: %1; border: 1px solid #FFFFFF; border-radius: 4px;").arg(hex));
    m_currentColorHex->setText(hex);
    m_currentColorHex->setStyleSheet("font-weight: bold; color: #FFFFFF; min-width: 60px;");
}

void PerKeyStudioDialog::onPickCustomColorClicked() {
    QColor col = QColorDialog::getColor(m_currentColor, this, tr("Select Key Color"));
    if (col.isValid()) {
        setCurrentColor(col);
        onPaintSelectedClicked();
    }
}

void PerKeyStudioDialog::onPaletteColorClicked(const QColor &color) {
    setCurrentColor(color);
    onPaintSelectedClicked();
}

void PerKeyStudioDialog::onPaintSelectedClicked() {
    bool anySelected = false;
    for (auto *key : m_keyboardCanvas->allKeys()) {
        if (key->isSelected()) {
            key->setColor(m_currentColor);
            anySelected = true;
        }
    }
    if (anySelected) {
        triggerLivePreviewIfEnabled();
    }
}

void PerKeyStudioDialog::onFillAllClicked() {
    for (auto *key : m_keyboardCanvas->allKeys()) {
        key->setColor(m_currentColor);
    }
    triggerLivePreviewIfEnabled();
}

void PerKeyStudioDialog::onKeyClicked(KeyCapButton *btn, Qt::KeyboardModifiers modifiers) {
    Q_UNUSED(modifiers);
    btn->setSelected(!btn->isSelected());
    updateSelectionCountLabel();
}

void PerKeyStudioDialog::onSelectAllClicked() {
    for (auto *key : m_keyboardCanvas->allKeys()) {
        key->setSelected(true);
    }
    updateSelectionCountLabel();
}

void PerKeyStudioDialog::onClearSelectionClicked() {
    for (auto *key : m_keyboardCanvas->allKeys()) {
        key->setSelected(false);
    }
    updateSelectionCountLabel();
}

void PerKeyStudioDialog::onInvertSelectionClicked() {
    for (auto *key : m_keyboardCanvas->allKeys()) {
        key->setSelected(!key->isSelected());
    }
    updateSelectionCountLabel();
}

void PerKeyStudioDialog::onSelectGroupClicked(int groupFlags) {
    for (auto *key : m_keyboardCanvas->allKeys()) {
        if (key->groupFlags() & groupFlags) {
            key->setSelected(true);
        }
    }
    updateSelectionCountLabel();
}

void PerKeyStudioDialog::updateSelectionCountLabel() {
    int count = 0;
    for (auto *key : m_keyboardCanvas->allKeys()) {
        if (key->isSelected()) count++;
    }
    m_selectionCountLabel->setText(tr("%1 keys selected").arg(count));
}

void PerKeyStudioDialog::onLivePreviewToggled(bool enabled) {
    if (enabled) {
        triggerLivePreviewIfEnabled();
    }
}

void PerKeyStudioDialog::triggerLivePreviewIfEnabled() {
    if (m_livePreviewCheck && m_livePreviewCheck->isChecked() && m_controller) {
        m_controller->previewCustomProfile(currentKeyColorsMap());
    }
}

QMap<int, QColor> PerKeyStudioDialog::currentKeyColorsMap() const {
    QMap<int, QColor> map;
    for (auto *key : m_keyboardCanvas->allKeys()) {
        map.insert(key->msiCode(), key->color());
    }
    return map;
}

void PerKeyStudioDialog::loadProfiles() {
    QSettings s(Settings::storageName());
    QStringList customModes = s.value("KeyboardStudio/CustomModes").toStringList();
    for (const auto &name : customModes) {
        if (m_modeCombo->findText(name) == -1) {
            m_modeCombo->addItem(name);
        }
    }

    QString active = s.value("KeyboardStudio/ActiveMode", "Default Violet").toString();
    for (const auto &p : PRESET_NAMES) {
        if (active.contains(p) || p.contains(active)) {
            active = p;
            break;
        }
    }
    int idx = m_modeCombo->findText(active);
    if (idx != -1) {
        m_modeCombo->setCurrentIndex(idx);
    } else {
        m_modeCombo->setCurrentIndex(0);
    }
    applyModeColors(m_modeCombo->currentText());
}

void PerKeyStudioDialog::applyModeColors(const QString &modeName) {
    QSettings s(Settings::storageName());
    QString jsonStr = s.value(QString("KeyboardStudio/ProfileData/%1").arg(modeName)).toString();
    if (!jsonStr.isEmpty()) {
        QJsonDocument doc = QJsonDocument::fromJson(jsonStr.toUtf8());
        if (doc.isObject()) {
            QJsonObject obj = doc.object();
            for (auto *key : m_keyboardCanvas->allKeys()) {
                QString keyStr = QString::number(key->msiCode());
                if (obj.contains(keyStr)) {
                    key->setColor(QColor(obj.value(keyStr).toString()));
                }
            }
            triggerLivePreviewIfEnabled();
            return;
        }
    }

    if (modeName.contains("Default Violet")) {
        for (auto *key : m_keyboardCanvas->allKeys()) {
            key->setColor(QColor("#F527C5"));
        }
    } else if (modeName.contains("Alternating")) {
        const QColor colorRed("#ED2788");
        const QColor colorBlue("#0F479F");
        for (auto *key : m_keyboardCanvas->allKeys()) {
            key->setColor(((key->row() + key->column()) % 2 == 0) ? colorRed : colorBlue);
        }
    } else if (modeName.contains("Border - Blue Core") || (modeName.contains("Red Border") && !modeName.contains("Blue Border"))) {
        const QColor borderRed("#ED2788");
        const QColor coreBlue("#0F479F");
        for (auto *key : m_keyboardCanvas->allKeys()) {
            key->setColor(key->isBorderKey() ? borderRed : coreBlue);
        }
    } else if (modeName.contains("Border - Red Core") || modeName.contains("Blue Border")) {
        const QColor borderBlue("#0F479F");
        const QColor coreRed("#ED2788");
        for (auto *key : m_keyboardCanvas->allKeys()) {
            key->setColor(key->isBorderKey() ? borderBlue : coreRed);
        }
    } else if (modeName.contains("Dual Wave")) {
        const QColor colorRed("#ED2788");
        const QColor colorBlue("#0F479F");
        for (auto *key : m_keyboardCanvas->allKeys()) {
            int wave = (key->row() + key->column()) % 4;
            key->setColor((wave < 2) ? colorRed : colorBlue);
        }
    } else if (modeName.contains("Crossfire")) {
        const QColor colorRed("#ED2788");
        const QColor colorBlue("#0F479F");
        for (auto *key : m_keyboardCanvas->allKeys()) {
            if ((key->groupFlags() & GroupWasd) || (key->groupFlags() & GroupArrow) || (key->groupFlags() & GroupPower)) {
                key->setColor(colorRed);
            } else if (key->groupFlags() & GroupFunction) {
                key->setColor((key->column() % 2 == 0) ? colorRed : colorBlue);
            } else {
                key->setColor(colorBlue);
            }
        }
    } else if (modeName.contains("Fire & Magma")) {
        for (auto *key : m_keyboardCanvas->allKeys()) {
            if (key->groupFlags() & GroupFunction) {
                key->setColor(QColor("#FDE047"));
            } else if (key->groupFlags() & GroupNumber) {
                key->setColor(QColor("#F59E0B"));
            } else if (key->groupFlags() & GroupAlpha) {
                key->setColor(QColor("#EA580C"));
            } else if (key->groupFlags() & GroupArrow) {
                key->setColor(QColor("#DC2626"));
            } else {
                key->setColor(QColor("#7F1D1D"));
            }
        }
    } else if (modeName.contains("Rainbow Wave")) {
        for (auto *key : m_keyboardCanvas->allKeys()) {
            int hue = static_cast<int>((key->column() / 19.0) * 360.0) % 360;
            key->setColor(QColor::fromHsv(hue, 230, 255));
        }
    } else if (modeName.contains("Neon Cyberpunk Sunset")) {
        for (auto *key : m_keyboardCanvas->allKeys()) {
            if ((key->groupFlags() & GroupWasd) || (key->groupFlags() & GroupArrow)) {
                key->setColor(QColor("#FFB800"));
            } else if (key->groupFlags() & GroupAlpha) {
                key->setColor(QColor("#FF007F"));
            } else if (key->groupFlags() & GroupNumber) {
                key->setColor(QColor("#A855F7"));
            } else if (key->groupFlags() & GroupFunction) {
                key->setColor(QColor("#00F0FF"));
            } else {
                key->setColor(QColor("#3B82F6"));
            }
        }
    } else if (modeName.contains("Emerald & Gold Luxury")) {
        for (auto *key : m_keyboardCanvas->allKeys()) {
            if ((key->groupFlags() & GroupWasd) || (key->groupFlags() & GroupArrow) || (key->groupFlags() & GroupPower)) {
                key->setColor(QColor("#FFD700"));
            } else if (key->groupFlags() & GroupModifier) {
                key->setColor(QColor("#F59E0B"));
            } else if (key->groupFlags() & GroupFunction) {
                key->setColor(QColor("#D97706"));
            } else {
                key->setColor(QColor("#00D655"));
            }
        }
    } else if (modeName.contains("Midnight Purple & Cyan")) {
        for (auto *key : m_keyboardCanvas->allKeys()) {
            if ((key->groupFlags() & GroupWasd) || (key->groupFlags() & GroupArrow)) {
                key->setColor(QColor("#00F0FF"));
            } else if (key->keyId() == "enter" || key->keyId() == "esc" || key->keyId() == "space" || (key->groupFlags() & GroupPower)) {
                key->setColor(QColor("#38BDF8"));
            } else if (key->groupFlags() & GroupNumber) {
                key->setColor(QColor("#A855F7"));
            } else if (key->groupFlags() & GroupFunction) {
                key->setColor(QColor("#06B6D4"));
            } else {
                key->setColor(QColor("#6D28D9"));
            }
        }
    } else if (modeName.contains("Tokyo Drift Neon")) {
        for (auto *key : m_keyboardCanvas->allKeys()) {
            if ((key->groupFlags() & GroupWasd) || (key->groupFlags() & GroupArrow)) {
                key->setColor(QColor("#39FF14"));
            } else if (key->groupFlags() & GroupAlpha) {
                key->setColor(QColor("#FF1493"));
            } else if (key->groupFlags() & GroupModifier) {
                key->setColor(QColor("#39FF14"));
            } else {
                key->setColor(QColor("#9333EA"));
            }
        }
    } else if (modeName.contains("Vampire Blood & Obsidian")) {
        for (auto *key : m_keyboardCanvas->allKeys()) {
            if ((key->groupFlags() & GroupWasd) || (key->groupFlags() & GroupArrow)) {
                key->setColor(QColor("#DC2626"));
            } else if (key->keyId() == "enter" || key->keyId() == "esc" || key->keyId() == "space" || (key->groupFlags() & GroupPower)) {
                key->setColor(QColor("#EF4444"));
            } else if (key->groupFlags() & GroupNumber) {
                key->setColor(QColor("#7F1D1D"));
            } else {
                key->setColor(QColor("#0A0A0C"));
            }
        }
    } else if (modeName.contains("Sunset Horizon Gradient")) {
        const QColor horizonColors[6] = {
            QColor("#FDE047"),
            QColor("#F59E0B"),
            QColor("#EA580C"),
            QColor("#E11D48"),
            QColor("#7C3AED"),
            QColor("#1E1B4B")
        };
        for (auto *key : m_keyboardCanvas->allKeys()) {
            int r = std::clamp(key->row(), 0, 5);
            key->setColor(horizonColors[r]);
        }
    } else if (modeName.contains("Ocean Abyss Gradient")) {
        const QColor oceanColors[6] = {
            QColor("#2DD4BF"),
            QColor("#38BDF8"),
            QColor("#0284C7"),
            QColor("#2563EB"),
            QColor("#1D4ED8"),
            QColor("#0F172A")
        };
        for (auto *key : m_keyboardCanvas->allKeys()) {
            int r = std::clamp(key->row(), 0, 5);
            key->setColor(oceanColors[r]);
        }
    } else if (modeName.contains("Pastel Candy Dream")) {
        for (auto *key : m_keyboardCanvas->allKeys()) {
            if (key->groupFlags() & GroupFunction) {
                key->setColor(QColor("#86EFAC"));
            } else if (key->groupFlags() & GroupNumber) {
                key->setColor(QColor("#7DD3FC"));
            } else if (key->groupFlags() & GroupAlpha) {
                key->setColor(QColor("#F472B6"));
            } else if ((key->groupFlags() & GroupWasd) || (key->groupFlags() & GroupArrow)) {
                key->setColor(QColor("#FDBA74"));
            } else {
                key->setColor(QColor("#C084FC"));
            }
        }
    } else if (modeName.contains("Solar Flare & Amber")) {
        for (auto *key : m_keyboardCanvas->allKeys()) {
            if ((key->groupFlags() & GroupWasd) || (key->groupFlags() & GroupArrow)) {
                key->setColor(QColor("#DC2626"));
            } else if (key->groupFlags() & GroupAlpha) {
                key->setColor(QColor("#FBBF24"));
            } else if (key->groupFlags() & GroupNumber) {
                key->setColor(QColor("#F59E0B"));
            } else {
                key->setColor(QColor("#EA580C"));
            }
        }
    } else if (modeName.contains("Interstellar Cosmic Wave")) {
        for (auto *key : m_keyboardCanvas->allKeys()) {
            if ((key->groupFlags() & GroupWasd) || (key->groupFlags() & GroupArrow)) {
                key->setColor(QColor("#EC4899"));
            } else if (key->keyId() == "enter" || key->keyId() == "space" || key->keyId() == "esc") {
                key->setColor(QColor("#06B6D4"));
            } else if (key->groupFlags() & GroupFunction) {
                key->setColor(QColor("#6366F1"));
            } else if (key->groupFlags() & GroupNumber) {
                key->setColor(QColor("#8B5CF6"));
            } else {
                key->setColor(QColor("#4C1D95"));
            }
        }
    } else if (modeName.contains("Matrix Code Reloaded")) {
        for (auto *key : m_keyboardCanvas->allKeys()) {
            if (key->groupFlags() & GroupWasd) {
                key->setColor(QColor("#4ADE80"));
            } else if ((key->groupFlags() & GroupArrow) || key->keyId() == "enter" || key->keyId() == "space" || key->keyId() == "esc") {
                key->setColor(QColor("#22C55E"));
            } else if (key->groupFlags() & GroupNumber) {
                key->setColor(QColor("#16A34A"));
            } else if (key->groupFlags() & GroupFunction) {
                key->setColor(QColor("#14532D"));
            } else {
                key->setColor(QColor("#000000"));
            }
        }
    }

    triggerLivePreviewIfEnabled();
}

void PerKeyStudioDialog::onModeChanged(int index) {
    if (index >= 0) {
        QString name = m_modeCombo->itemText(index);
        applyModeColors(name);
        m_statusLabel->setText(tr("Loaded mode: %1").arg(name));
    }
}

void PerKeyStudioDialog::onNewModeClicked() {
    bool ok = false;
    QString name = QInputDialog::getText(this, tr("New Custom Mode"),
                                         tr("Enter a name for your custom lighting mode:"),
                                         QLineEdit::Normal, "", &ok);
    if (!ok || name.trimmed().isEmpty()) return;
    name = name.trimmed();

    if (m_modeCombo->findText(name) != -1) {
        QMessageBox::warning(this, tr("Mode Exists"), tr("A mode with this name already exists."));
        return;
    }

    QSettings s(Settings::storageName());
    QStringList customModes = s.value("KeyboardStudio/CustomModes").toStringList();
    customModes.append(name);
    s.setValue("KeyboardStudio/CustomModes", customModes);

    m_modeCombo->addItem(name);
    m_modeCombo->setCurrentText(name);

    saveCurrentProfileToSettings(name);
    m_statusLabel->setText(tr("Created and saved mode: %1").arg(name));
}

void PerKeyStudioDialog::onSaveModeClicked() {
    QString currentName = m_modeCombo->currentText();
    if (currentName.isEmpty()) return;

    if (PRESET_NAMES.contains(currentName)) {
        bool ok = false;
        QString newName = QInputDialog::getText(this, tr("Save Custom Mode"),
                                               tr("Built-in presets cannot be overwritten. Enter a name to save as a new custom mode:"),
                                               QLineEdit::Normal, currentName + " (Custom)", &ok);
        if (!ok || newName.trimmed().isEmpty()) return;
        currentName = newName.trimmed();

        QSettings s(Settings::storageName());
        QStringList customModes = s.value("KeyboardStudio/CustomModes").toStringList();
        if (!customModes.contains(currentName)) {
            customModes.append(currentName);
            s.setValue("KeyboardStudio/CustomModes", customModes);
            m_modeCombo->addItem(currentName);
        }
        m_modeCombo->setCurrentText(currentName);
    }

    saveCurrentProfileToSettings(currentName);
    m_statusLabel->setText(tr("Mode '%1' saved successfully.").arg(currentName));
}

void PerKeyStudioDialog::saveCurrentProfileToSettings(const QString &modeName) {
    QJsonObject obj;
    for (auto *key : m_keyboardCanvas->allKeys()) {
        obj.insert(QString::number(key->msiCode()), key->color().name(QColor::HexRgb).toUpper());
    }
    QJsonDocument doc(obj);
    QString jsonStr = QString::fromUtf8(doc.toJson(QJsonDocument::Compact));

    QSettings s(Settings::storageName());
    s.setValue(QString("KeyboardStudio/ProfileData/%1").arg(modeName), jsonStr);
    s.setValue("KeyboardStudio/ActiveMode", modeName);
    s.sync();
}

void PerKeyStudioDialog::onDeleteModeClicked() {
    QString currentName = m_modeCombo->currentText();
    if (PRESET_NAMES.contains(currentName)) {
        QMessageBox::information(this, tr("Cannot Delete"), tr("Built-in preset modes cannot be deleted."));
        return;
    }

    auto res = QMessageBox::question(this, tr("Delete Mode"),
                                     tr("Are you sure you want to delete custom mode '%1'?").arg(currentName),
                                     QMessageBox::Yes | QMessageBox::No);
    if (res != QMessageBox::Yes) return;

    QSettings s(Settings::storageName());
    QStringList customModes = s.value("KeyboardStudio/CustomModes").toStringList();
    customModes.removeAll(currentName);
    s.setValue("KeyboardStudio/CustomModes", customModes);
    s.remove(QString("KeyboardStudio/ProfileData/%1").arg(currentName));
    s.sync();

    int idx = m_modeCombo->findText(currentName);
    if (idx != -1) {
        m_modeCombo->removeItem(idx);
    }
    m_statusLabel->setText(tr("Deleted mode '%1'").arg(currentName));
}

void PerKeyStudioDialog::onApplyFirmwareClicked() {
    if (!m_controller) {
        m_statusLabel->setText(tr("Error: Controller not connected"));
        return;
    }

    QMap<int, QColor> keyColors = currentKeyColorsMap();
    m_controller->applyCustomProfile(keyColors, true);

    QString modeName = m_modeCombo->currentText();
    saveCurrentProfileToSettings(modeName);

    m_statusLabel->setText(tr("Applied to keyboard firmware (0% CPU, persistent)."));
    QMessageBox::information(this, tr("Firmware Saved"),
                             tr("Your per-key RGB configuration has been written directly to the keyboard controller firmware!\n\n"
                                "It will persist with 0% CPU usage across reboots."));
}
