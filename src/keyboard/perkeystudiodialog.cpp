#include "perkeystudiodialog.h"
#include "klc_controller.h"
#include "settings.h"

#include <QApplication>
#include <QBrush>
#include <QColorDialog>
#include <QFileDialog>
#include <QFont>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPen>
#include <QScrollBar>
#include <QSet>
#include <QSettings>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace {

constexpr double kPadX = 14.0;
constexpr double kPadY = 14.0;
constexpr double kEditPadX = 24.0;
constexpr double kEditPadY = 22.0;
constexpr double kMinUnit = 42.0;
constexpr double kFineSnapStep = 0.01;
constexpr double kMinZoom = 0.40;
constexpr double kMaxZoom = 4.00;

double clampNonNeg(double v) {
    return std::max(0.0, v);
}

double clampPositiveSize(double v) {
    return std::max(0.01, v);
}

QPushButton *makeActionBtn(const QString &text, QWidget *parent, bool bold = false) {
    auto *btn = new QPushButton(text, parent);
    btn->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
    if (bold) {
        btn->setStyleSheet("font-weight: bold;");
    }
    return btn;
}

} // namespace

const QStringList PerKeyStudioDialog::PRESET_NAMES = KeyboardLayoutStore::builtInColorModeNames();

// ============================================================================
// KeyCapButton
// ============================================================================

KeyCapButton::KeyCapButton(const KeyDefinition &def, QWidget *parent)
    : QWidget(parent), m_def(def)
{
    setMinimumSize(1, 1);
    setAttribute(Qt::WA_Hover, true);
    setCursor(Qt::PointingHandCursor);
    refreshTooltip();
}

void KeyCapButton::setDefinition(const KeyDefinition &def) {
    m_def = def;
    refreshTooltip();
    update();
}

void KeyCapButton::setPositionUnits(double x, double y) {
    m_def.x = std::max(0.0, x);
    m_def.y = std::max(0.0, y);
    m_def.column = qRound(m_def.x);
    m_def.row = qRound(m_def.y);
    refreshTooltip();
}

void KeyCapButton::setSizeUnits(double width, double height) {
    m_def.unitWidth = clampPositiveSize(width);
    m_def.unitHeight = clampPositiveSize(height);
    refreshTooltip();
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

void KeyCapButton::setEditMode(bool enabled) {
    if (m_editMode != enabled) {
        m_editMode = enabled;
        setCursor(enabled ? Qt::OpenHandCursor : Qt::PointingHandCursor);
        refreshTooltip();
        update();
    }
}

void KeyCapButton::setUnitPixels(double unitPx) {
    if (!qFuzzyCompare(m_unitPx, unitPx)) {
        m_unitPx = unitPx;
        update();
    }
}

void KeyCapButton::refreshTooltip() {
    const QString title = m_def.secondaryLabel.isEmpty()
                              ? m_def.label
                              : QString("%1 / %2").arg(m_def.label, m_def.secondaryLabel);
    if (m_editMode) {
        setToolTip(tr("%1 (MSI: %2)\nX: %3u, Y: %4u | Size: %5u x %6u\nDrag to move (Shift = 0.01u fine) | Ctrl+Wheel = Zoom | Right-click for options")
                       .arg(title)
                       .arg(m_def.msiCode)
                       .arg(QString::number(m_def.x, 'f', 2))
                       .arg(QString::number(m_def.y, 'f', 2))
                       .arg(QString::number(m_def.unitWidth, 'f', 2))
                       .arg(QString::number(m_def.unitHeight, 'f', 2)));
    } else {
        setToolTip(QString("%1 (MSI: %2)").arg(title, QString::number(m_def.msiCode)));
    }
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
        if (m_editMode) {
            setCursor(Qt::ClosedHandCursor);
            emit editPressed(this, event->globalPosition().toPoint(), event->modifiers());
            event->accept();
        } else {
            emit clicked(this, event->modifiers());
            event->ignore();
        }
        return;
    }
    QWidget::mousePressEvent(event);
}

void KeyCapButton::mouseMoveEvent(QMouseEvent *event) {
    if (m_editMode && (event->buttons() & Qt::LeftButton)) {
        emit editMoved(this, event->globalPosition().toPoint(), event->modifiers());
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void KeyCapButton::mouseReleaseEvent(QMouseEvent *event) {
    if (m_editMode && event->button() == Qt::LeftButton) {
        setCursor(Qt::OpenHandCursor);
        emit editReleased(this, event->globalPosition().toPoint(), event->modifiers());
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void KeyCapButton::wheelEvent(QWheelEvent *event) {
    if (event->modifiers() & Qt::ControlModifier) {
        event->ignore();
        return;
    }
    QWidget::wheelEvent(event);
}

void KeyCapButton::contextMenuEvent(QContextMenuEvent *event) {
    if (m_editMode) {
        emit contextMenuRequested(this, event->globalPos());
        event->accept();
        return;
    }
    QWidget::contextMenuEvent(event);
}

void KeyCapButton::paintEvent(QPaintEvent *event) {
    Q_UNUSED(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    if (width() < 4 || height() < 4) {
        p.fillRect(rect(), m_color.isValid() ? m_color : QColor(26, 28, 34));
        return;
    }

    const qreal vScale = std::max(0.35, m_unitPx / 46.0);
    const qreal borderW = m_selected ? std::clamp(2.0 * vScale, 1.2, 4.5)
                                     : (m_hovered ? std::clamp(1.2 * vScale, 1.0, 3.0)
                                                  : std::clamp(1.0 * vScale, 0.9, 2.5));
    const qreal margin = std::clamp(borderW * 0.5 + 0.5, 0.8, 3.5);
    const QRectF r = QRectF(rect()).adjusted(margin, margin, -margin, -margin);
    const qreal radius = std::min(5.0 * vScale, std::min(r.width(), r.height()) * 0.24);

    QColor bgColor;
    if (m_selected) {
        bgColor = QColor(48, 52, 62);
    } else if (m_hovered) {
        bgColor = QColor(38, 41, 49);
    } else {
        bgColor = QColor(26, 28, 34);
    }

    p.setBrush(bgColor);
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(r, radius, radius);

    if (m_color.isValid() && (m_color.red() > 10 || m_color.green() > 10 || m_color.blue() > 10)) {
        const QColor glowColor(m_color.red(), m_color.green(), m_color.blue(), m_selected ? 75 : 42);
        const qreal glowSpan = std::min(20.0 * vScale, r.height() * 0.68);
        QLinearGradient glowGrad(0, r.bottom() - glowSpan, 0, r.bottom());
        glowGrad.setColorAt(0.0, QColor(m_color.red(), m_color.green(), m_color.blue(), 0));
        glowGrad.setColorAt(1.0, glowColor);
        p.setBrush(glowGrad);
        p.drawRoundedRect(r, radius, radius);
    }

    if (m_selected) {
        p.setPen(QPen(m_editMode ? QColor(59, 130, 246) : QColor(255, 255, 255), borderW));
    } else if (m_hovered) {
        p.setPen(QPen(QColor(150, 158, 172), borderW));
    } else if (m_editMode) {
        p.setPen(QPen(QColor(96, 165, 250, 150), borderW, Qt::DashLine));
    } else {
        p.setPen(QPen(QColor(62, 67, 78), borderW));
    }
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(r, radius, radius);

    if (m_def.hasLedDot && r.width() >= 14.0 && r.height() >= 14.0) {
        const qreal dotD = std::clamp(2.5 * vScale, 2.0, 5.0);
        const QRectF dotRect(r.right() - dotD - std::clamp(2.5 * vScale, 2.0, 6.0),
                             r.top() + std::clamp(2.5 * vScale, 2.0, 6.0),
                             dotD, dotD);
        p.setBrush(QColor(226, 232, 240, 215));
        p.setPen(Qt::NoPen);
        p.drawEllipse(dotRect);
    }

    const qreal barH = std::clamp(r.height() * 0.14, 1.5, 3.2 * vScale);
    const qreal padH = std::min(3.0 * vScale, r.width() * 0.12);
    const qreal padTop = std::min(1.5 * vScale, r.height() * 0.08);
    const qreal padBot = barH + std::clamp(4.0 * vScale, 2.0, 12.0);
    const QRectF contentRect = r.adjusted(padH, padTop, -padH, -padBot);

    const bool showSecondary = !m_def.secondaryLabel.isEmpty() &&
                               contentRect.height() >= 25.0 &&
                               contentRect.width() >= 14.0;
    QRectF textRect = contentRect;
    if (showSecondary) {
        QFont secFont = p.font();
        secFont.setBold(false);
        const qreal secPt = std::clamp(6.8 * vScale, 4.5, 22.0);
        secFont.setPointSizeF(secPt);
        const QFontMetricsF secFm(secFont);
        if (secFm.height() <= contentRect.height() * 0.48 &&
            secFm.horizontalAdvance(m_def.secondaryLabel) <= contentRect.width() - 2.0) {
            const QRectF secRect(contentRect.left() + 1.0, contentRect.top(),
                                 contentRect.width() - 2.0, secFm.height());
            p.setFont(secFont);
            p.setPen(QColor(148, 163, 184, 220));
            p.drawText(secRect, Qt::AlignLeft | Qt::AlignTop, m_def.secondaryLabel);
            textRect.setTop(secRect.bottom());
        }
    }

    const qreal homingReserve = m_def.hasHomingBar ? std::clamp(3.0 * vScale, 2.0, 7.0) : 0.0;
    textRect.setBottom(textRect.bottom() - homingReserve);

    if (textRect.height() >= 5.0 && textRect.width() >= 4.0) {
        QFont f = p.font();
        f.setBold(true);
        qreal pt = std::clamp((showSecondary ? 8.5 : 9.0) * vScale, 4.5, 42.0);
        const qreal minSinglePt = std::min(3.2, pt);
        int flags = Qt::AlignCenter;
        bool fitsSingle = false;
        while (pt >= minSinglePt) {
            f.setPointSizeF(pt);
            const QFontMetricsF fm(f);
            if (fm.horizontalAdvance(m_def.label) <= textRect.width() &&
                fm.height() <= textRect.height()) {
                fitsSingle = true;
                break;
            }
            pt -= std::max(0.25, pt * 0.08);
        }
        if (!fitsSingle && textRect.height() >= 18.0 && m_def.label.contains(QLatin1Char(' '))) {
            flags = Qt::AlignCenter | Qt::TextWordWrap;
            pt = std::clamp(7.5 * vScale, 3.8, 32.0);
            while (pt > minSinglePt) {
                f.setPointSizeF(pt);
                const QFontMetricsF fm(f);
                const QRectF br = fm.boundingRect(textRect, flags, m_def.label);
                if (br.width() <= textRect.width() + 1.0 && br.height() <= textRect.height() + 1.0) {
                    break;
                }
                pt -= std::max(0.3, pt * 0.08);
            }
        }
        f.setPointSizeF(std::max(minSinglePt, pt));
        p.setFont(f);
        p.setPen(QColor(248, 250, 252));
        p.drawText(textRect, flags, m_def.label);
    }

    if (m_def.hasHomingBar && r.width() >= 12.0 && r.height() >= 14.0) {
        const qreal hBarW = std::clamp(r.width() * 0.24, 5.0, 14.0 * vScale);
        const qreal hBarH = std::clamp(1.3 * vScale, 1.0, 2.6);
        const QRectF hBar(r.center().x() - hBarW * 0.5,
                          contentRect.bottom() - hBarH - 0.5,
                          hBarW, hBarH);
        p.setBrush(QColor(203, 213, 225, 200));
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(hBar, hBarH * 0.5, hBarH * 0.5);
    }

    const qreal barInsetX = std::min(5.0 * vScale, r.width() * 0.2);
    const qreal barBotMargin = std::clamp(2.0 * vScale, 1.0, 6.0);
    const QRectF ledBar(r.left() + barInsetX, r.bottom() - barH - barBotMargin,
                        std::max(2.0, r.width() - 2.0 * barInsetX), barH);
    p.setBrush(m_color.isValid() ? m_color : QColor(0, 0, 0));
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(ledBar, barH * 0.5, barH * 0.5);
}

// ============================================================================
// KeyboardCanvasWidget
// ============================================================================

KeyboardCanvasWidget::KeyboardCanvasWidget(QWidget *parent)
    : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setLayoutKeys(KeyboardLayoutStore::builtInPreset(KeyboardLayoutStore::defaultPresetName()).keys);
}

QList<KeyDefinition> KeyboardCanvasWidget::layoutKeys() const {
    QList<KeyDefinition> result;
    result.reserve(m_keys.size());
    for (const auto *key : m_keys) {
        result.append(key->definition());
    }
    return result;
}

KeyCapButton *KeyboardCanvasWidget::findKey(int msiCode) const {
    for (auto *key : m_keys) {
        if (key->msiCode() == msiCode) {
            return key;
        }
    }
    return nullptr;
}

KeyCapButton *KeyboardCanvasWidget::findKeyById(const QString &keyId) const {
    for (auto *key : m_keys) {
        if (key->keyId() == keyId) {
            return key;
        }
    }
    return nullptr;
}

KeyCapButton *KeyboardCanvasWidget::createKeyWidget(const KeyDefinition &def, const QColor &color) {
    auto *btn = new KeyCapButton(def, this);
    btn->setColor(color);
    btn->setEditMode(m_editMode);

    connect(btn, &KeyCapButton::clicked, this, [this](KeyCapButton *b, Qt::KeyboardModifiers) {
        b->setSelected(!b->isSelected());
        m_activeKey = b;
        emit keySelectionChanged();
        emit activeKeyChanged(b);
    });
    connect(btn, &KeyCapButton::editPressed, this, &KeyboardCanvasWidget::onKeyEditPressed);
    connect(btn, &KeyCapButton::editMoved, this, &KeyboardCanvasWidget::onKeyEditMoved);
    connect(btn, &KeyCapButton::editReleased, this, &KeyboardCanvasWidget::onKeyEditReleased);
    connect(btn, &KeyCapButton::contextMenuRequested, this, &KeyboardCanvasWidget::onKeyContextMenu);

    btn->show();
    return btn;
}

void KeyboardCanvasWidget::setLayoutKeys(const QList<KeyDefinition> &keys, const QMap<int, QColor> &preserveColors) {
    m_activeKey = nullptr;
    m_dragTargets.clear();
    m_dragActive = false;

    for (auto *old : m_keys) {
        old->hide();
        old->setParent(nullptr);
        old->deleteLater();
    }
    m_keys.clear();

    for (const auto &def : keys) {
        const QColor col = preserveColors.value(def.msiCode, QColor(245, 39, 197));
        m_keys.append(createKeyWidget(def, col));
    }

    recomputeLayoutMetrics();
    updateGeometry();
    repositionKeyWidgets();
    update();
    emit keySelectionChanged();
    emit activeKeyChanged(nullptr);
}

KeyCapButton *KeyboardCanvasWidget::addKey(const KeyDefinition &def, const QColor &initialColor) {
    KeyDefinition normalized = def;
    normalized.x = clampNonNeg(normalized.x);
    normalized.y = clampNonNeg(normalized.y);
    normalized.unitWidth = clampPositiveSize(normalized.unitWidth);
    normalized.unitHeight = clampPositiveSize(normalized.unitHeight);
    normalized.row = qRound(normalized.y);
    normalized.column = qRound(normalized.x);
    normalized.id = KeyboardLayoutStore::uniqueKeyId(
        normalized.id.isEmpty() ? normalized.label : normalized.id,
        normalized.msiCode,
        layoutKeys());

    auto *btn = createKeyWidget(normalized, initialColor);
    m_keys.append(btn);

    for (auto *k : m_keys) {
        k->setSelected(k == btn);
    }
    m_activeKey = btn;

    recomputeLayoutMetrics();
    updateGeometry();
    repositionKeyWidgets();
    update();

    emit keySelectionChanged();
    emit activeKeyChanged(btn);
    emit layoutChanged();
    return btn;
}

bool KeyboardCanvasWidget::updateKeyDefinition(const QString &keyId, const KeyDefinition &updated) {
    KeyCapButton *btn = findKeyById(keyId);
    if (!btn) {
        return false;
    }

    KeyDefinition clean = updated;
    clean.id = keyId;
    clean.x = clampNonNeg(clean.x);
    clean.y = clampNonNeg(clean.y);
    clean.unitWidth = clampPositiveSize(clean.unitWidth);
    clean.unitHeight = clampPositiveSize(clean.unitHeight);
    clean.row = qRound(clean.y);
    clean.column = qRound(clean.x);

    btn->setDefinition(clean);
    recomputeLayoutMetrics();
    updateGeometry();
    repositionKeyWidgets();
    update();
    emit activeKeyChanged(btn);
    emit layoutChanged();
    return true;
}

int KeyboardCanvasWidget::removeKeysById(const QStringList &keyIds) {
    if (keyIds.isEmpty()) {
        return 0;
    }
    const QSet<QString> idSet(keyIds.cbegin(), keyIds.cend());
    int removed = 0;

    for (int i = m_keys.size() - 1; i >= 0; --i) {
        KeyCapButton *btn = m_keys.at(i);
        if (idSet.contains(btn->keyId())) {
            if (m_activeKey == btn) {
                m_activeKey = nullptr;
            }
            m_keys.removeAt(i);
            btn->hide();
            btn->setParent(nullptr);
            btn->deleteLater();
            ++removed;
        }
    }

    if (removed > 0) {
        recomputeLayoutMetrics();
        updateGeometry();
        repositionKeyWidgets();
        update();
        emit keySelectionChanged();
        emit activeKeyChanged(m_activeKey);
        emit layoutChanged();
    }
    return removed;
}

bool KeyboardCanvasWidget::moveKey(const QString &keyId, double x, double y) {
    KeyCapButton *btn = findKeyById(keyId);
    if (!btn) {
        return false;
    }
    btn->setPositionUnits(clampNonNeg(x), clampNonNeg(y));
    recomputeLayoutMetrics();
    updateGeometry();
    repositionKeyWidgets();
    update();
    emit activeKeyChanged(btn);
    emit layoutChanged();
    return true;
}

void KeyboardCanvasWidget::setEditMode(bool enabled) {
    if (m_editMode == enabled) {
        return;
    }
    m_editMode = enabled;
    m_dragActive = false;
    m_dragTargets.clear();

    for (auto *btn : m_keys) {
        btn->setEditMode(enabled);
    }

    recomputeLayoutMetrics();
    updateGeometry();
    repositionKeyWidgets();
    update();
}

void KeyboardCanvasWidget::setSnapStep(double step) {
    const double clamped = std::clamp(step, 0.01, 1.0);
    if (!qFuzzyCompare(m_snapStep, clamped)) {
        m_snapStep = clamped;
        update();
    }
}

void KeyboardCanvasWidget::setKeyGap(double gapUnits) {
    const double clamped = std::clamp(gapUnits, 0.0, 0.50);
    if (!qFuzzyCompare(m_keyGap, clamped)) {
        m_keyGap = clamped;
        repositionKeyWidgets();
        update();
    }
}

void KeyboardCanvasWidget::setZoomFactor(double factor) {
    const double clamped = std::clamp(factor, kMinZoom, kMaxZoom);
    if (!qFuzzyCompare(m_zoomFactor, clamped)) {
        m_zoomFactor = clamped;
        updateGeometry();
        repositionKeyWidgets();
        update();
        emit zoomChanged(m_zoomFactor);
    }
}

double KeyboardCanvasWidget::baseFitUnitPixels() const {
    const double extraW = m_editMode ? 1.0 : 0.0;
    const double extraH = m_editMode ? 0.5 : 0.0;
    const double spanW = std::max(1.0, m_maxLogicalRight + extraW);
    const double spanH = std::max(1.0, m_maxLogicalBottom + extraH);
    const double padX = m_editMode ? kEditPadX : kPadX;
    const double padY = m_editMode ? kEditPadY : kPadY;

    double refW = width();
    double refH = height();
    if (QWidget *vp = parentWidget()) {
        if (auto *sa = qobject_cast<QScrollArea *>(vp->parentWidget())) {
            const QSize maxVp = sa->maximumViewportSize();
            if (maxVp.isValid() && maxVp.width() > 60 && maxVp.height() > 60) {
                refW = maxVp.width();
                refH = maxVp.height();
            }
        }
    }
    const double availW = std::max(100.0, refW - 2.0 * padX);
    const double availH = std::max(100.0, refH - 2.0 * padY);
    return std::max(kMinUnit, std::min(availW / spanW, availH / spanH));
}

QPointF KeyboardCanvasWidget::suggestNextKeyPosition() const {
    if (m_keys.isEmpty()) {
        return QPointF(0.0, 0.0);
    }

    double maxRight = 0.0;
    for (const auto *key : m_keys) {
        maxRight = std::max(maxRight, key->posX() + key->unitWidth());
    }
    const double suggestedX = std::ceil(maxRight * 4.0) / 4.0 + 0.25;
    return QPointF(suggestedX, 0.0);
}

void KeyboardCanvasWidget::recomputeLayoutMetrics() {
    double maxR = 1.0;
    double maxB = 1.0;

    for (const auto *key : m_keys) {
        maxR = std::max(maxR, key->posX() + key->unitWidth());
        maxB = std::max(maxB, key->posY() + key->unitHeight());
    }

    m_maxLogicalRight = maxR;
    m_maxLogicalBottom = maxB;

    const QSet<QString> borderIds = KeyboardLayoutStore::computeBorderKeyIds(layoutKeys());
    for (auto *key : m_keys) {
        key->setBorderKey(borderIds.contains(key->keyId()));
    }
}

void KeyboardCanvasWidget::repositionKeyWidgets() {
    const double extraW = m_editMode ? 1.0 : 0.0;
    const double extraH = m_editMode ? 0.5 : 0.0;
    const double spanW = std::max(1.0, m_maxLogicalRight + extraW);
    const double spanH = std::max(1.0, m_maxLogicalBottom + extraH);
    const double padX = m_editMode ? kEditPadX : kPadX;
    const double padY = m_editMode ? kEditPadY : kPadY;

    // Single unified vector scale so 1.0u length, 1.0u height, and key gaps scale identically.
    m_unitPx = std::max(8.0, baseFitUnitPixels() * m_zoomFactor);

    const double usedW = spanW * m_unitPx;
    const double usedH = spanH * m_unitPx;
    m_originX = std::max(padX, (width() - usedW) * 0.5);
    m_originY = std::max(padY, (height() - usedH) * 0.5);

    const double gapPx = m_keyGap * m_unitPx;
    for (auto *btn : m_keys) {
        const double rawW = btn->unitWidth() * m_unitPx;
        const double rawH = btn->unitHeight() * m_unitPx;
        const double effGapW = std::min(gapPx, std::max(0.0, rawW - 2.0));
        const double effGapH = std::min(gapPx, std::max(0.0, rawH - 2.0));
        const int x = qRound(m_originX + btn->posX() * m_unitPx + effGapW * 0.5);
        const int y = qRound(m_originY + btn->posY() * m_unitPx + effGapH * 0.5);
        const int w = std::max(2, qRound(rawW - effGapW));
        const int h = std::max(2, qRound(rawH - effGapH));
        btn->setUnitPixels(m_unitPx);
        btn->setGeometry(x, y, w, h);
    }
}

QSize KeyboardCanvasWidget::minimumSizeHint() const {
    const double extraW = m_editMode ? 1.0 : 0.0;
    const double extraH = m_editMode ? 0.5 : 0.0;
    const double spanW = std::max(1.0, m_maxLogicalRight + extraW);
    const double spanH = std::max(1.0, m_maxLogicalBottom + extraH);
    const double padX = m_editMode ? kEditPadX : kPadX;
    const double padY = m_editMode ? kEditPadY : kPadY;
    const double targetUnit = (m_zoomFactor > 1.0)
                                  ? baseFitUnitPixels() * m_zoomFactor
                                  : kMinUnit * m_zoomFactor;
    const int w = qCeil(spanW * targetUnit + 2.0 * padX);
    const int h = qCeil(spanH * targetUnit + 2.0 * padY);
    if (m_zoomFactor > 1.0) {
        return QSize(w, h);
    }
    return QSize(std::max(460, w), std::max(220, h));
}

QSize KeyboardCanvasWidget::sizeHint() const {
    return minimumSizeHint();
}

void KeyboardCanvasWidget::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    repositionKeyWidgets();
}

void KeyboardCanvasWidget::paintEvent(QPaintEvent *event) {
    Q_UNUSED(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    // Draw recessed keyboard deck backing so keys always read crisply in both dark & light themes
    const QRectF deckRect = QRectF(rect()).adjusted(4, 4, -4, -4);
    p.setBrush(QColor(17, 19, 24));
    p.setPen(QPen(m_editMode ? QColor(59, 130, 246, 170) : QColor(48, 52, 62), m_editMode ? 1.5 : 1.0));
    p.drawRoundedRect(deckRect, 8.0, 8.0);

    if (!m_editMode) {
        return;
    }

    p.setRenderHint(QPainter::Antialiasing, false);
    const double spanW = m_maxLogicalRight + 1.0;
    const double spanH = m_maxLogicalBottom + 0.5;
    const double gridLeft = m_originX;
    const double gridTop = m_originY;
    const double gridRight = std::min(static_cast<double>(width() - 10), m_originX + spanW * m_unitPx);
    const double gridBottom = std::min(static_cast<double>(height() - 10), m_originY + spanH * m_unitPx);

    // Determine finest renderable grid subdivision (>= 4.5 px spacing so hairlines stay distinct)
    double minorStep = m_snapStep;
    if (minorStep * m_unitPx < 4.5) {
        if (m_snapStep < 0.05 && 0.05 * m_unitPx >= 4.5) {
            minorStep = 0.05;
        } else if (m_snapStep < 0.10 && 0.10 * m_unitPx >= 4.5) {
            minorStep = 0.10;
        } else if (m_snapStep < 0.125 && 0.125 * m_unitPx >= 4.5) {
            minorStep = 0.125;
        } else if (0.25 * m_unitPx >= 4.5) {
            minorStep = 0.25;
        } else {
            minorStep = 0.50;
        }
    }

    const QPen finePen(QColor(255, 255, 255, 13), 1.0);
    const QPen quarterPen(QColor(148, 163, 184, 28), 1.0);
    const QPen halfPen(QColor(148, 163, 184, 40), 1.0);
    const QPen majorPen(QColor(148, 163, 184, 68), 1.0);

    auto drawGridPass = [&](double stepU, const QPen &pen, int skipMultipleOfBase = 0) {
        p.setPen(pen);
        const int maxX = qFloor(spanW / stepU + 1e-6);
        for (int i = 0; i <= maxX; ++i) {
            if (skipMultipleOfBase > 0 && (i % skipMultipleOfBase == 0)) continue;
            const double px = m_originX + (i * stepU) * m_unitPx;
            if (px > gridRight + 0.5 || px > width() - 10) break;
            p.drawLine(QLineF(px, gridTop, px, gridBottom));
        }
        const int maxY = qFloor(spanH / stepU + 1e-6);
        for (int i = 0; i <= maxY; ++i) {
            if (skipMultipleOfBase > 0 && (i % skipMultipleOfBase == 0)) continue;
            const double py = m_originY + (i * stepU) * m_unitPx;
            if (py > gridBottom + 0.5 || py > height() - 10) break;
            p.drawLine(QLineF(gridLeft, py, gridRight, py));
        }
    };

    // Tier 1: Fine sub-grid lines (matches active snap or sharpest fine multiple)
    if (minorStep < 0.249) {
        drawGridPass(minorStep, finePen);
    }
    // Tier 2: Quarter-unit (0.25u) landmarks
    if (0.25 * m_unitPx >= 4.5) {
        drawGridPass(0.25, quarterPen, 2);
    }
    // Tier 3: Half-unit (0.50u) landmarks
    if (0.50 * m_unitPx >= 4.5) {
        drawGridPass(0.50, halfPen, 2);
    }
    // Tier 4: Full 1.00u major pitch lines
    drawGridPass(1.0, majorPen);

    // Subtle unit coordinate ruler labels along top & left gutters
    if (m_unitPx >= 24.0) {
        QFont rulerFont = p.font();
        rulerFont.setPointSizeF(7.0);
        p.setFont(rulerFont);
        p.setPen(QColor(148, 163, 184, 155));
        const int maxMajorX = qFloor(spanW + 1e-6);
        for (int i = 0; i <= maxMajorX; ++i) {
            const double px = m_originX + i * m_unitPx;
            if (px > gridRight + 0.5 || px > width() - 14) break;
            p.drawText(QRectF(px - 10.0, gridTop - 16.0, 20.0, 14.0), Qt::AlignCenter, QString::number(i));
        }
        const int maxMajorY = qFloor(spanH + 1e-6);
        for (int i = 0; i <= maxMajorY; ++i) {
            const double py = m_originY + i * m_unitPx;
            if (py > gridBottom + 0.5 || py > height() - 14) break;
            p.drawText(QRectF(4.0, py - 7.0, gridLeft - 8.0, 14.0), Qt::AlignRight | Qt::AlignVCenter, QString::number(i));
        }
    }

    // Highlight selected keys' full logical pitch slot [x..x+w] to show the uniform key gap around the keycap
    p.setPen(QPen(QColor(56, 189, 248, 130), 1.0, Qt::DotLine));
    p.setBrush(Qt::NoBrush);
    for (const auto *btn : m_keys) {
        if (!btn->isSelected()) continue;
        const QRectF slotRect(
            m_originX + btn->posX() * m_unitPx,
            m_originY + btn->posY() * m_unitPx,
            btn->unitWidth() * m_unitPx,
            btn->unitHeight() * m_unitPx);
        p.drawRect(slotRect);
    }
}

double KeyboardCanvasWidget::snapValue(double val, bool fineOverride) const {
    if (fineOverride || !m_snapEnabled) {
        return std::round(val / kFineSnapStep) * kFineSnapStep;
    }
    return std::round(val / m_snapStep) * m_snapStep;
}

void KeyboardCanvasWidget::onKeyEditPressed(KeyCapButton *btn, const QPoint &globalPos, Qt::KeyboardModifiers modifiers) {
    m_dragActive = true;
    m_dragMoved = false;
    m_dragStartGlobal = globalPos;
    m_dragTargets.clear();

    if (modifiers & Qt::ControlModifier) {
        btn->setSelected(!btn->isSelected());
    } else if (!btn->isSelected()) {
        for (auto *k : m_keys) {
            k->setSelected(k == btn);
        }
    }

    m_activeKey = btn;
    for (auto *k : m_keys) {
        if (k->isSelected()) {
            m_dragTargets.append({k, k->posX(), k->posY()});
        }
    }

    emit keySelectionChanged();
    emit activeKeyChanged(btn);
}

void KeyboardCanvasWidget::onKeyEditMoved(KeyCapButton *btn, const QPoint &globalPos, Qt::KeyboardModifiers modifiers) {
    Q_UNUSED(btn);
    if (!m_dragActive || m_dragTargets.isEmpty()) {
        return;
    }

    const QPoint pixelDelta = globalPos - m_dragStartGlobal;
    if (!m_dragMoved) {
        if (pixelDelta.manhattanLength() < QApplication::startDragDistance()) {
            return;
        }
        m_dragMoved = true;
    }

    const double rawDx = pixelDelta.x() / std::max(1.0, m_unitPx);
    const double rawDy = pixelDelta.y() / std::max(1.0, m_unitPx);
    const bool fine = (modifiers & Qt::ShiftModifier);

    const DragKeyStart &lead = m_dragTargets.first();
    const double snappedLeadX = snapValue(lead.startX + rawDx, fine);
    const double snappedLeadY = snapValue(lead.startY + rawDy, fine);

    double dx = snappedLeadX - lead.startX;
    double dy = snappedLeadY - lead.startY;

    double minX = lead.startX;
    double minY = lead.startY;
    for (const auto &t : m_dragTargets) {
        minX = std::min(minX, t.startX);
        minY = std::min(minY, t.startY);
    }
    dx = std::max(dx, -minX);
    dy = std::max(dy, -minY);

    for (const auto &t : m_dragTargets) {
        t.btn->setPositionUnits(clampNonNeg(t.startX + dx), clampNonNeg(t.startY + dy));
    }

    recomputeLayoutMetrics();
    repositionKeyWidgets();
    update();
    emit keyPositionDragged(m_activeKey ? m_activeKey : lead.btn);
    emit layoutChanged();
}

void KeyboardCanvasWidget::onKeyEditReleased(KeyCapButton *btn, const QPoint &globalPos, Qt::KeyboardModifiers modifiers) {
    Q_UNUSED(globalPos);
    if (m_dragActive && !m_dragMoved && !(modifiers & Qt::ControlModifier)) {
        for (auto *k : m_keys) {
            k->setSelected(k == btn);
        }
        m_activeKey = btn;
        emit keySelectionChanged();
        emit activeKeyChanged(btn);
    }

    if (m_dragMoved) {
        updateGeometry();
        repositionKeyWidgets();
        update();
    }

    m_dragActive = false;
    m_dragMoved = false;
    m_dragTargets.clear();
}

void KeyboardCanvasWidget::onKeyContextMenu(KeyCapButton *btn, const QPoint &globalPos) {
    if (!m_editMode || !btn) {
        return;
    }
    if (!btn->isSelected()) {
        for (auto *k : m_keys) {
            k->setSelected(k == btn);
        }
        m_activeKey = btn;
        emit keySelectionChanged();
        emit activeKeyChanged(btn);
    }

    QMenu menu(this);
    QAction *editAct = menu.addAction(tr("Edit Key Properties..."));
    QAction *dupAct = menu.addAction(tr("Duplicate Key"));
    menu.addSeparator();
    QAction *removeAct = menu.addAction(tr("Remove Key"));

    QAction *chosen = menu.exec(globalPos);
    if (chosen == editAct) {
        emit editKeyRequested(btn);
    } else if (chosen == dupAct) {
        emit duplicateKeyRequested(btn);
    } else if (chosen == removeAct) {
        emit removeKeyRequested(btn);
    }
}

void KeyboardCanvasWidget::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton && !m_editMode) {
        m_isPaintDragging = true;
    }
}

void KeyboardCanvasWidget::mouseMoveEvent(QMouseEvent *event) {
    if (!m_editMode && m_isPaintDragging && (event->buttons() & Qt::LeftButton)) {
        QWidget *child = childAt(event->pos());
        auto *btn = qobject_cast<KeyCapButton *>(child);
        if (btn && !btn->isSelected()) {
            btn->setSelected(true);
            m_activeKey = btn;
            emit keySelectionChanged();
            emit activeKeyChanged(btn);
        }
    }
}

void KeyboardCanvasWidget::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        m_isPaintDragging = false;
    }
}

void KeyboardCanvasWidget::wheelEvent(QWheelEvent *event) {
    if (event->modifiers() & Qt::ControlModifier) {
        const int dy = event->angleDelta().y();
        if (dy != 0) {
            emit wheelZoomRequested(dy, event->position().toPoint());
        }
        event->accept();
        return;
    }
    QWidget::wheelEvent(event);
}

void KeyboardCanvasWidget::contextMenuEvent(QContextMenuEvent *event) {
    if (!m_editMode) {
        QWidget::contextMenuEvent(event);
        return;
    }

    const QPoint pos = event->pos();
    if (qobject_cast<KeyCapButton *>(childAt(pos))) {
        return;
    }

    const double rawX = std::max(0.0, (pos.x() - m_originX) / std::max(1.0, m_unitPx) - 0.5);
    const double rawY = std::max(0.0, (pos.y() - m_originY) / std::max(1.0, m_unitPx) - 0.5);
    const double ux = clampNonNeg(snapValue(rawX, false));
    const double uy = clampNonNeg(snapValue(rawY, false));

    QMenu menu(this);
    QAction *addAct = menu.addAction(tr("Add Key Here (X=%1u, Y=%2u)...")
                                         .arg(QString::number(ux, 'f', 2), QString::number(uy, 'f', 2)));
    if (menu.exec(event->globalPos()) == addAct) {
        emit addKeyAtRequested(ux, uy);
    }
}

// ============================================================================
// KeyEditorDialog
// ============================================================================

KeyEditorDialog::KeyEditorDialog(bool isNewKey,
                                 const QList<KeyDefinition> &existingKeys,
                                 const KeyDefinition &initialDef,
                                 KlcController *controller,
                                 const QMap<int, QColor> &currentColors,
                                 QWidget *parent)
    : QDialog(parent),
      m_isNewKey(isNewKey),
      m_controller(controller),
      m_currentColors(currentColors),
      m_baseDef(initialDef)
{
    setWindowTitle(isNewKey ? tr("Add Custom / Missing Key") : tr("Edit Key Properties"));
    setMinimumWidth(470);
    setupUi(existingKeys, initialDef);
}

void KeyEditorDialog::setupUi(const QList<KeyDefinition> &existingKeys, const KeyDefinition &initialDef) {
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 16, 16, 16);
    root->setSpacing(12);

    auto *infoLbl = new QLabel(
        m_isNewKey
            ? tr("Pick a missing MSI key from the catalog or enter a custom label and MSI code, then set where it sits on your laptop.")
            : tr("Adjust this key's label, MSI hardware code, or physical size and coordinates."),
        this);
    infoLbl->setWordWrap(true);
    root->addWidget(infoLbl);

    auto *form = new QFormLayout();
    form->setSpacing(8);

    if (m_isNewKey) {
        m_catalogCombo = new QComboBox(this);
        populateCatalog(existingKeys);
        connect(m_catalogCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
                this, &KeyEditorDialog::onCatalogIndexChanged);
        form->addRow(tr("Key Template:"), m_catalogCombo);
    }

    m_labelEdit = new QLineEdit(initialDef.label, this);
    m_labelEdit->setMaxLength(16);
    m_labelEdit->setPlaceholderText(tr("e.g., HOME, NP 7, MENU, MACRO"));
    form->addRow(tr("Keycap Label:"), m_labelEdit);

    auto *codeRow = new QHBoxLayout();
    m_msiCodeSpin = new QSpinBox(this);
    m_msiCodeSpin->setRange(0, 255);
    m_msiCodeSpin->setValue(std::clamp(initialDef.msiCode, 0, 255));
    codeRow->addWidget(m_msiCodeSpin, 1);

    m_flashBtn = makeActionBtn(tr("Flash Key on Hardware"), this);
    m_flashBtn->setEnabled(m_controller && m_controller->isConnected());
    m_flashBtn->setToolTip(m_flashBtn->isEnabled()
                               ? tr("Briefly highlights this MSI code on your physical keyboard to verify its LED location")
                               : tr("Keyboard RGB controller not connected"));
    connect(m_flashBtn, &QPushButton::clicked, this, &KeyEditorDialog::onFlashHardwareKeyClicked);
    codeRow->addWidget(m_flashBtn);
    form->addRow(tr("MSI Code (0-255):"), codeRow);

    auto *posRow = new QHBoxLayout();
    m_xSpin = new QDoubleSpinBox(this);
    m_xSpin->setRange(0.0, 1000.0);
    m_xSpin->setSingleStep(0.05);
    m_xSpin->setDecimals(2);
    m_xSpin->setSuffix(tr(" u"));
    m_xSpin->setValue(initialDef.x);
    posRow->addWidget(new QLabel(tr("X:"), this));
    posRow->addWidget(m_xSpin);

    m_ySpin = new QDoubleSpinBox(this);
    m_ySpin->setRange(0.0, 1000.0);
    m_ySpin->setSingleStep(0.05);
    m_ySpin->setDecimals(2);
    m_ySpin->setSuffix(tr(" u"));
    m_ySpin->setValue(initialDef.y);
    posRow->addWidget(new QLabel(tr("Y:"), this));
    posRow->addWidget(m_ySpin);
    form->addRow(tr("Position (units):"), posRow);

    auto *sizeRow = new QHBoxLayout();
    m_wSpin = new QDoubleSpinBox(this);
    m_wSpin->setRange(0.01, 1000.0);
    m_wSpin->setSingleStep(0.05);
    m_wSpin->setDecimals(2);
    m_wSpin->setSuffix(tr(" u"));
    m_wSpin->setToolTip(tr("Key length in uniform units (1.00 u width = 1.00 u height)"));
    m_wSpin->setValue(initialDef.unitWidth > 0.0 ? initialDef.unitWidth : 1.0);
    sizeRow->addWidget(new QLabel(tr("Length (W):"), this));
    sizeRow->addWidget(m_wSpin);

    m_hSpin = new QDoubleSpinBox(this);
    m_hSpin->setRange(0.01, 1000.0);
    m_hSpin->setSingleStep(0.05);
    m_hSpin->setDecimals(2);
    m_hSpin->setSuffix(tr(" u"));
    m_hSpin->setToolTip(tr("Key height in uniform units (1.00 u height = 1.00 u length)"));
    m_hSpin->setValue(initialDef.unitHeight > 0.0 ? initialDef.unitHeight : 1.0);
    sizeRow->addWidget(new QLabel(tr("Height (H):"), this));
    sizeRow->addWidget(m_hSpin);
    form->addRow(tr("Dimensions (1:1 u):"), sizeRow);

    m_groupCombo = new QComboBox(this);
    const struct GroupItem {
        const char *name;
        int flag;
    } groups[] = {
        {"Alpha", GroupAlpha},
        {"Number", GroupNumber},
        {"Function", GroupFunction},
        {"WASD", GroupAlpha | GroupWasd},
        {"Arrow", GroupArrow},
        {"Modifier", GroupModifier},
        {"Navigation", GroupNav},
        {"Numpad", GroupNumpad},
        {"Power", GroupPower},
        {"Custom / Other", GroupNone}
    };
    int selectedGroupIdx = 9;
    for (int i = 0; i < 10; ++i) {
        m_groupCombo->addItem(tr(groups[i].name), groups[i].flag);
        if (initialDef.groupFlags != GroupNone && (initialDef.groupFlags & groups[i].flag) == groups[i].flag) {
            selectedGroupIdx = i;
        }
    }
    m_groupCombo->setCurrentIndex(selectedGroupIdx);
    form->addRow(tr("Selection Group:"), m_groupCombo);

    root->addLayout(form);

    auto *btnRow = new QHBoxLayout();
    btnRow->addStretch();
    auto *cancelBtn = makeActionBtn(tr("Cancel"), this);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    btnRow->addWidget(cancelBtn);

    auto *okBtn = makeActionBtn(m_isNewKey ? tr("Add Key") : tr("Apply Changes"), this, true);
    okBtn->setDefault(true);
    connect(okBtn, &QPushButton::clicked, this, [this]() {
        if (m_labelEdit->text().trimmed().isEmpty()) {
            m_labelEdit->setText(QString("K%1").arg(m_msiCodeSpin->value()));
        }
        accept();
    });
    btnRow->addWidget(okBtn);
    root->addLayout(btnRow);

    if (m_catalogCombo && m_catalogCombo->count() > 1) {
        m_catalogCombo->setCurrentIndex(1);
    }
}

void KeyEditorDialog::populateCatalog(const QList<KeyDefinition> &existingKeys) {
    QSet<int> presentCodes;
    for (const auto &k : existingKeys) {
        presentCodes.insert(k.msiCode);
    }

    m_catalogCombo->addItem(tr("(Custom Key - Manual Entry)"), -1);

    const QVector<MsiKeyCatalogEntry> catalog = KeyboardLayoutStore::knownMsiKeyCatalog();
    for (int pass = 0; pass < 2; ++pass) {
        const bool wantMissing = (pass == 0);
        for (int i = 0; i < catalog.size(); ++i) {
            const auto &e = catalog.at(i);
            const bool isMissing = !presentCodes.contains(e.msiCode);
            if (isMissing != wantMissing) continue;

            const QString prefix = isMissing ? tr("[Missing] ") : QString("[%1] ").arg(e.category);
            const QString text = QString("%1%2 (MSI %3, %4ux%5u)")
                                     .arg(prefix, e.displayName)
                                     .arg(e.msiCode)
                                     .arg(QString::number(e.defaultWidth, 'g', 3))
                                     .arg(QString::number(e.defaultHeight, 'g', 3));
            m_catalogCombo->addItem(text, i);
        }
    }
}

void KeyEditorDialog::onCatalogIndexChanged(int index) {
    if (!m_catalogCombo || index < 0) return;
    const int catIdx = m_catalogCombo->itemData(index).toInt();
    if (catIdx < 0) return;

    const QVector<MsiKeyCatalogEntry> catalog = KeyboardLayoutStore::knownMsiKeyCatalog();
    if (catIdx >= catalog.size()) return;

    const MsiKeyCatalogEntry &entry = catalog.at(catIdx);
    m_labelEdit->setText(entry.defaultLabel);
    m_msiCodeSpin->setValue(entry.msiCode);
    m_wSpin->setValue(entry.defaultWidth);
    m_hSpin->setValue(entry.defaultHeight);

    for (int i = 0; i < m_groupCombo->count(); ++i) {
        if (m_groupCombo->itemData(i).toInt() == entry.groupFlags) {
            m_groupCombo->setCurrentIndex(i);
            break;
        }
    }
}

void KeyEditorDialog::onFlashHardwareKeyClicked() {
    if (!m_controller) return;
    QMap<int, QColor> testMap;
    for (auto it = m_currentColors.constBegin(); it != m_currentColors.constEnd(); ++it) {
        testMap.insert(it.key(), QColor(12, 12, 16));
    }
    testMap.insert(m_msiCodeSpin->value(), QColor(0, 240, 255));
    m_controller->previewCustomProfile(testMap);
}

KeyDefinition KeyEditorDialog::resultDefinition() const {
    KeyDefinition def = m_baseDef;
    def.label = m_labelEdit->text().trimmed();
    if (def.label.isEmpty()) {
        def.label = QString("K%1").arg(m_msiCodeSpin->value());
    }
    def.msiCode = m_msiCodeSpin->value();
    def.x = m_xSpin->value();
    def.y = m_ySpin->value();
    def.unitWidth = m_wSpin->value();
    def.unitHeight = m_hSpin->value();
    def.row = qRound(def.y);
    def.column = qRound(def.x);
    def.groupFlags = m_groupCombo->currentData().toInt();
    return def;
}

// ============================================================================
// PerKeyStudioDialog
// ============================================================================

PerKeyStudioDialog::PerKeyStudioDialog(QWidget *parent, KlcController *controller)
    : QDialog(parent), m_controller(controller)
{
    setWindowTitle(tr("Per-Key RGB Studio"));
    setMinimumSize(1040, 760);
    setStyleSheet("QGroupBox { font-weight: bold; margin-top: 8px; padding-top: 10px; }"
                  "QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 6px; }"
                  "QPushButton { padding: 4px 9px; }"
                  "QComboBox { padding: 4px 8px; }");

    setupUi();
    loadLayoutPresets();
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
    rootLayout->setContentsMargins(16, 14, 16, 14);
    rootLayout->setSpacing(10);

    // Header Row
    auto *headerLayout = new QHBoxLayout();
    auto *titleLabel = new QLabel(tr("Per-Key RGB Studio"), this);
    titleLabel->setStyleSheet("font-size: 16px; font-weight: bold;");
    headerLayout->addWidget(titleLabel);
    headerLayout->addStretch();

    auto *zoomLbl = new QLabel(tr("Zoom:"), this);
    headerLayout->addWidget(zoomLbl);

    m_zoomOutBtn = makeActionBtn(tr("-"), this);
    m_zoomOutBtn->setAutoDefault(false);
    m_zoomOutBtn->setFixedWidth(28);
    m_zoomOutBtn->setToolTip(tr("Zoom out keyboard view (Ctrl + Mouse Wheel Down)"));
    connect(m_zoomOutBtn, &QPushButton::clicked, this, &PerKeyStudioDialog::onZoomOutClicked);
    headerLayout->addWidget(m_zoomOutBtn);

    m_zoomResetBtn = makeActionBtn(tr("100%"), this);
    m_zoomResetBtn->setAutoDefault(false);
    m_zoomResetBtn->setMinimumWidth(54);
    m_zoomResetBtn->setToolTip(tr("Reset vector zoom to 100% (Fit)"));
    connect(m_zoomResetBtn, &QPushButton::clicked, this, &PerKeyStudioDialog::onZoomResetClicked);
    headerLayout->addWidget(m_zoomResetBtn);

    m_zoomInBtn = makeActionBtn(tr("+"), this);
    m_zoomInBtn->setAutoDefault(false);
    m_zoomInBtn->setFixedWidth(28);
    m_zoomInBtn->setToolTip(tr("Zoom in keyboard view vectorially (Ctrl + Mouse Wheel Up)"));
    connect(m_zoomInBtn, &QPushButton::clicked, this, &PerKeyStudioDialog::onZoomInClicked);
    headerLayout->addWidget(m_zoomInBtn);

    headerLayout->addSpacing(8);

    m_editLayoutBtn = makeActionBtn(tr("Edit Key Layout"), this, true);
    m_editLayoutBtn->setCheckable(true);
    m_editLayoutBtn->setToolTip(tr("Add missing keys and drag keys to match your laptop's physical keyboard"));
    connect(m_editLayoutBtn, &QPushButton::toggled, this, &PerKeyStudioDialog::onEditLayoutToggled);
    headerLayout->addWidget(m_editLayoutBtn);
    rootLayout->addLayout(headerLayout);

    // Aligned Grid: Color Modes & Laptop Layout Presets + Collapsible Layout Edit Panel
    setupLayoutToolbar(rootLayout);

    // Center: Scrollable Physical Keyboard Canvas
    m_keyboardBox = new QGroupBox(tr("Physical Keyboard Layout (Click keys to select or drag across keys)"), this);
    auto *kbLayout = new QVBoxLayout(m_keyboardBox);
    kbLayout->setContentsMargins(8, 12, 8, 8);

    m_canvasScrollArea = new QScrollArea(m_keyboardBox);
    m_canvasScrollArea->setWidgetResizable(true);
    m_canvasScrollArea->setFrameShape(QFrame::NoFrame);

    m_keyboardCanvas = new KeyboardCanvasWidget(m_canvasScrollArea);
    connect(m_keyboardCanvas, &KeyboardCanvasWidget::keySelectionChanged,
            this, &PerKeyStudioDialog::updateSelectionCountLabel);
    connect(m_keyboardCanvas, &KeyboardCanvasWidget::activeKeyChanged,
            this, &PerKeyStudioDialog::onActiveKeyChanged);
    connect(m_keyboardCanvas, &KeyboardCanvasWidget::keyPositionDragged,
            this, &PerKeyStudioDialog::syncInspectorFromKey);
    connect(m_keyboardCanvas, &KeyboardCanvasWidget::layoutChanged,
            this, &PerKeyStudioDialog::onCanvasLayoutChanged);
    connect(m_keyboardCanvas, &KeyboardCanvasWidget::editKeyRequested,
            this, &PerKeyStudioDialog::onEditSpecificKey);
    connect(m_keyboardCanvas, &KeyboardCanvasWidget::duplicateKeyRequested,
            this, &PerKeyStudioDialog::onDuplicateSpecificKey);
    connect(m_keyboardCanvas, &KeyboardCanvasWidget::removeKeyRequested,
            this, &PerKeyStudioDialog::onRemoveSpecificKey);
    connect(m_keyboardCanvas, &KeyboardCanvasWidget::addKeyAtRequested,
            this, &PerKeyStudioDialog::onAddKeyAt);
    connect(m_keyboardCanvas, &KeyboardCanvasWidget::zoomChanged,
            this, &PerKeyStudioDialog::onCanvasZoomChanged);
    connect(m_keyboardCanvas, &KeyboardCanvasWidget::wheelZoomRequested,
            this, [this](int deltaY, const QPoint &canvasPos) {
                const double factor = (deltaY > 0) ? 1.15 : (1.0 / 1.15);
                const QPoint vpPos = m_keyboardCanvas->mapTo(m_canvasScrollArea->viewport(), canvasPos);
                applyZoomPreservingViewport(m_keyboardCanvas->zoomFactor() * factor, QPointF(vpPos));
            });

    m_canvasScrollArea->setWidget(m_keyboardCanvas);
    kbLayout->addWidget(m_canvasScrollArea);
    rootLayout->addWidget(m_keyboardBox, 1);

    // Selection & Swatches
    setupSelectionRow(rootLayout);
    setupColorPalette();

    // Bottom Bar
    auto *bottomBarLayout = new QHBoxLayout();
    bottomBarLayout->setSpacing(10);

    m_livePreviewCheck = new QCheckBox(tr("Live Hardware Preview"), this);
    m_livePreviewCheck->setChecked(true);
    connect(m_livePreviewCheck, &QCheckBox::toggled, this, &PerKeyStudioDialog::onLivePreviewToggled);
    bottomBarLayout->addWidget(m_livePreviewCheck);

    m_statusLabel = new QLabel(this);
    m_statusLabel->setStyleSheet("font-weight: bold;");
    m_statusLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    bottomBarLayout->addWidget(m_statusLabel, 1);

    auto *applyFirmwareBtn = makeActionBtn(tr("Apply to Keyboard (Firmware - 0% CPU)"), this, true);
    applyFirmwareBtn->setStyleSheet("font-weight: bold; padding: 6px 16px;");
    connect(applyFirmwareBtn, &QPushButton::clicked, this, &PerKeyStudioDialog::onApplyFirmwareClicked);
    bottomBarLayout->addWidget(applyFirmwareBtn);

    auto *closeBtn = makeActionBtn(tr("Close"), this);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    bottomBarLayout->addWidget(closeBtn);

    rootLayout->addLayout(bottomBarLayout);
}

void PerKeyStudioDialog::setupLayoutToolbar(QVBoxLayout *rootLayout) {
    auto *topGrid = new QGridLayout();
    topGrid->setHorizontalSpacing(8);
    topGrid->setVerticalSpacing(6);

    auto *modeLabel = new QLabel(tr("Color Mode:"), this);
    modeLabel->setStyleSheet("font-weight: bold;");
    topGrid->addWidget(modeLabel, 0, 0);

    m_modeCombo = new QComboBox(this);
    m_modeCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_modeCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_modeCombo->setMinimumContentsLength(24);
    m_modeCombo->setMinimumWidth(240);
    for (const auto &name : PRESET_NAMES) {
        m_modeCombo->addItem(name);
    }
    connect(m_modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &PerKeyStudioDialog::onModeChanged);
    topGrid->addWidget(m_modeCombo, 0, 1);

    m_newModeBtn = makeActionBtn(tr("New Mode"), this);
    connect(m_newModeBtn, &QPushButton::clicked, this, &PerKeyStudioDialog::onNewModeClicked);
    topGrid->addWidget(m_newModeBtn, 0, 2);

    m_saveModeBtn = makeActionBtn(tr("Save Mode"), this);
    connect(m_saveModeBtn, &QPushButton::clicked, this, &PerKeyStudioDialog::onSaveModeClicked);
    topGrid->addWidget(m_saveModeBtn, 0, 3);

    m_deleteModeBtn = makeActionBtn(tr("Delete Mode"), this);
    connect(m_deleteModeBtn, &QPushButton::clicked, this, &PerKeyStudioDialog::onDeleteModeClicked);
    topGrid->addWidget(m_deleteModeBtn, 0, 4);

    auto *layoutLbl = new QLabel(tr("Laptop Layout:"), this);
    layoutLbl->setStyleSheet("font-weight: bold;");
    topGrid->addWidget(layoutLbl, 1, 0);

    m_layoutCombo = new QComboBox(this);
    m_layoutCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_layoutCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_layoutCombo->setMinimumContentsLength(24);
    m_layoutCombo->setMinimumWidth(240);
    connect(m_layoutCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &PerKeyStudioDialog::onLayoutPresetChanged);
    topGrid->addWidget(m_layoutCombo, 1, 1);

    m_saveLayoutBtn = makeActionBtn(tr("Save Layout"), this);
    connect(m_saveLayoutBtn, &QPushButton::clicked, this, &PerKeyStudioDialog::onSaveLayoutClicked);
    topGrid->addWidget(m_saveLayoutBtn, 1, 2);

    m_saveLayoutAsBtn = makeActionBtn(tr("Save As..."), this);
    connect(m_saveLayoutAsBtn, &QPushButton::clicked, this, &PerKeyStudioDialog::onSaveLayoutAsClicked);
    topGrid->addWidget(m_saveLayoutAsBtn, 1, 3);

    m_deleteLayoutBtn = makeActionBtn(tr("Delete Layout"), this);
    connect(m_deleteLayoutBtn, &QPushButton::clicked, this, &PerKeyStudioDialog::onDeleteLayoutClicked);
    topGrid->addWidget(m_deleteLayoutBtn, 1, 4);

    m_exportLayoutBtn = makeActionBtn(tr("Export..."), this);
    connect(m_exportLayoutBtn, &QPushButton::clicked, this, &PerKeyStudioDialog::onExportLayoutClicked);
    topGrid->addWidget(m_exportLayoutBtn, 1, 5);

    m_importLayoutBtn = makeActionBtn(tr("Import..."), this);
    connect(m_importLayoutBtn, &QPushButton::clicked, this, &PerKeyStudioDialog::onImportLayoutClicked);
    topGrid->addWidget(m_importLayoutBtn, 1, 6);

    topGrid->setColumnStretch(1, 1);
    rootLayout->addLayout(topGrid);

    // Collapsible Key Layout Editor Card (2 neat sub-rows)
    m_layoutEditBar = new QFrame(this);
    m_layoutEditBar->setFrameShape(QFrame::StyledPanel);
    m_layoutEditBar->setFrameShadow(QFrame::Plain);
    auto *editOuter = new QVBoxLayout(m_layoutEditBar);
    editOuter->setContentsMargins(10, 8, 10, 8);
    editOuter->setSpacing(6);

    auto *actionsRow = new QHBoxLayout();
    actionsRow->setSpacing(6);

    m_addKeyBtn = makeActionBtn(tr("+ Add Key..."), m_layoutEditBar, true);
    connect(m_addKeyBtn, &QPushButton::clicked, this, &PerKeyStudioDialog::onAddKeyClicked);
    actionsRow->addWidget(m_addKeyBtn);

    m_editKeyBtn = makeActionBtn(tr("Edit Key..."), m_layoutEditBar);
    connect(m_editKeyBtn, &QPushButton::clicked, this, &PerKeyStudioDialog::onEditSelectedKeyClicked);
    actionsRow->addWidget(m_editKeyBtn);

    m_duplicateKeyBtn = makeActionBtn(tr("Duplicate"), m_layoutEditBar);
    connect(m_duplicateKeyBtn, &QPushButton::clicked, this, [this]() {
        onDuplicateSpecificKey(primaryEditableKey());
    });
    actionsRow->addWidget(m_duplicateKeyBtn);

    m_removeKeyBtn = makeActionBtn(tr("Remove Key"), m_layoutEditBar);
    connect(m_removeKeyBtn, &QPushButton::clicked, this, &PerKeyStudioDialog::onRemoveSelectedKeysClicked);
    actionsRow->addWidget(m_removeKeyBtn);

    actionsRow->addSpacing(6);
    m_snapGridCheck = new QCheckBox(tr("Snap:"), m_layoutEditBar);
    m_snapGridCheck->setChecked(true);
    connect(m_snapGridCheck, &QCheckBox::toggled, this, &PerKeyStudioDialog::onSnapToggled);
    actionsRow->addWidget(m_snapGridCheck);

    m_snapStepCombo = new QComboBox(m_layoutEditBar);
    m_snapStepCombo->setToolTip(tr("Snap grid & fine background grid step size in unified units (u)"));
    const struct SnapOpt {
        const char *label;
        double step;
    } snapOpts[] = {
        {"0.01 u", 0.01},
        {"0.05 u", 0.05},
        {"0.10 u", 0.10},
        {"0.125 u", 0.125},
        {"0.25 u", 0.25},
        {"0.50 u", 0.50}
    };
    for (const auto &opt : snapOpts) {
        m_snapStepCombo->addItem(tr(opt.label), opt.step);
    }
    m_snapStepCombo->setCurrentIndex(1); // 0.05 u default
    connect(m_snapStepCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &PerKeyStudioDialog::onSnapStepComboChanged);
    actionsRow->addWidget(m_snapStepCombo);

    actionsRow->addSpacing(6);
    actionsRow->addWidget(new QLabel(tr("Gap:"), m_layoutEditBar));
    m_keyGapSpin = new QDoubleSpinBox(m_layoutEditBar);
    m_keyGapSpin->setRange(0.0, 0.50);
    m_keyGapSpin->setSingleStep(0.01);
    m_keyGapSpin->setDecimals(2);
    m_keyGapSpin->setSuffix(tr(" u"));
    m_keyGapSpin->setValue(0.10);
    m_keyGapSpin->setMinimumWidth(76);
    m_keyGapSpin->setToolTip(tr("Uniform gap between adjacent keys in unified units (u), scaled vectorially with zoom"));
    connect(m_keyGapSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &PerKeyStudioDialog::onKeyGapSpinChanged);
    actionsRow->addWidget(m_keyGapSpin);

    m_resetLayoutBtn = makeActionBtn(tr("Reset Preset"), m_layoutEditBar);
    m_resetLayoutBtn->setToolTip(tr("Revert layout changes back to the saved preset"));
    connect(m_resetLayoutBtn, &QPushButton::clicked, this, &PerKeyStudioDialog::onResetLayoutClicked);
    actionsRow->addWidget(m_resetLayoutBtn);

    actionsRow->addStretch();
    auto *hintLbl = new QLabel(tr("Shift+Drag = 0.01u • Ctrl+Wheel = Zoom"), m_layoutEditBar);
    actionsRow->addWidget(hintLbl);
    editOuter->addLayout(actionsRow);

    auto *inspectorRow = new QHBoxLayout();
    inspectorRow->setSpacing(8);

    m_inspectorKeyLabel = new QLabel(tr("Selected Key: None"), m_layoutEditBar);
    m_inspectorKeyLabel->setStyleSheet("font-weight: bold;");
    m_inspectorKeyLabel->setMinimumWidth(160);
    inspectorRow->addWidget(m_inspectorKeyLabel);

    inspectorRow->addWidget(new QLabel(tr("MSI Code:"), m_layoutEditBar));
    m_inspectorMsiSpin = new QSpinBox(m_layoutEditBar);
    m_inspectorMsiSpin->setRange(0, 255);
    m_inspectorMsiSpin->setMinimumWidth(68);
    m_inspectorMsiSpin->setEnabled(false);
    connect(m_inspectorMsiSpin, QOverload<int>::of(&QSpinBox::valueChanged),
            this, &PerKeyStudioDialog::onKeyInspectorSpinChanged);
    inspectorRow->addWidget(m_inspectorMsiSpin);

    auto makeSpin = [this](double minV, double maxV, double step, double initVal) {
        auto *spin = new QDoubleSpinBox(m_layoutEditBar);
        spin->setRange(minV, maxV);
        spin->setSingleStep(step);
        spin->setDecimals(2);
        spin->setSuffix(tr(" u"));
        spin->setValue(initVal);
        spin->setMinimumWidth(82);
        spin->setEnabled(false);
        connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
                this, &PerKeyStudioDialog::onKeyInspectorSpinChanged);
        return spin;
    };

    inspectorRow->addWidget(new QLabel(tr("X:"), m_layoutEditBar));
    m_posXSpin = makeSpin(0.0, 1000.0, 0.05, 0.0);
    inspectorRow->addWidget(m_posXSpin);

    inspectorRow->addWidget(new QLabel(tr("Y:"), m_layoutEditBar));
    m_posYSpin = makeSpin(0.0, 1000.0, 0.05, 0.0);
    inspectorRow->addWidget(m_posYSpin);

    inspectorRow->addWidget(new QLabel(tr("Length (W):"), m_layoutEditBar));
    m_widthSpin = makeSpin(0.01, 1000.0, 0.05, 1.0);
    inspectorRow->addWidget(m_widthSpin);

    inspectorRow->addWidget(new QLabel(tr("Height (H):"), m_layoutEditBar));
    m_heightSpin = makeSpin(0.01, 1000.0, 0.05, 1.0);
    inspectorRow->addWidget(m_heightSpin);

    inspectorRow->addStretch();
    editOuter->addLayout(inspectorRow);

    m_layoutEditBar->setVisible(false);
    rootLayout->addWidget(m_layoutEditBar);
}

void PerKeyStudioDialog::setupSelectionRow(QVBoxLayout *rootLayout) {
    auto *selectionLayout = new QHBoxLayout();
    selectionLayout->setSpacing(4);

    auto *selLabel = new QLabel(tr("Select:"), this);
    selLabel->setStyleSheet("font-weight: bold;");
    selectionLayout->addWidget(selLabel);

    auto addSelBtn = [&](const QString &text, auto slotFn) {
        auto *btn = makeActionBtn(text, this);
        btn->setStyleSheet("padding: 4px 7px;");
        connect(btn, &QPushButton::clicked, this, slotFn);
        selectionLayout->addWidget(btn);
    };

    addSelBtn(tr("All"), [this]() { onSelectAllClicked(); });
    addSelBtn(tr("None"), [this]() { onClearSelectionClicked(); });
    addSelBtn(tr("Invert"), [this]() { onInvertSelectionClicked(); });

    selectionLayout->addSpacing(6);

    const struct GroupBtnDef {
        const char *label;
        int flag;
    } groupBtns[] = {
        {"WASD", GroupWasd},
        {"Arrows", GroupArrow},
        {"F1-F12", GroupFunction},
        {"Numbers", GroupNumber},
        {"Alpha", GroupAlpha},
        {"Mods", GroupModifier},
        {"Nav", GroupNav},
        {"Numpad", GroupNumpad},
        {"Power", GroupPower}
    };
    for (const auto &gb : groupBtns) {
        const int flag = gb.flag;
        addSelBtn(tr(gb.label), [this, flag]() { onSelectGroupClicked(flag); });
    }

    selectionLayout->addStretch();
    m_selectionCountLabel = new QLabel(tr("0 keys selected"), this);
    m_selectionCountLabel->setStyleSheet("font-weight: bold;");
    m_selectionCountLabel->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Preferred);
    m_selectionCountLabel->setMinimumWidth(110);
    m_selectionCountLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    selectionLayout->addWidget(m_selectionCountLabel);

    rootLayout->addLayout(selectionLayout);
}

void PerKeyStudioDialog::setupColorPalette() {
    auto *paletteBox = new QGroupBox(tr("Color Tools && Swatches (Click any swatch to paint selected keys)"), this);
    auto *pLayout = new QHBoxLayout(paletteBox);
    pLayout->setContentsMargins(10, 12, 10, 10);
    pLayout->setSpacing(5);

    m_currentColorChip = new QLabel(this);
    m_currentColorChip->setObjectName("colorChip");
    m_currentColorChip->setFixedSize(32, 24);
    m_currentColorChip->setStyleSheet("background-color: #ED2788; border: 1px solid #777; border-radius: 4px;");
    pLayout->addWidget(m_currentColorChip);

    m_currentColorHex = new QLabel("#ED2788", this);
    m_currentColorHex->setStyleSheet("font-weight: bold; min-width: 60px;");
    pLayout->addWidget(m_currentColorHex);

    auto *pickBtn = makeActionBtn(tr("Custom..."), this);
    connect(pickBtn, &QPushButton::clicked, this, &PerKeyStudioDialog::onPickCustomColorClicked);
    pLayout->addWidget(pickBtn);

    pLayout->addSpacing(6);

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
        swBtn->setFixedSize(22, 22);
        swBtn->setToolTip(QString("%1 (%2)").arg(sw.name, sw.hex));
        swBtn->setStyleSheet(QString("background-color: %1; border: 1px solid #555; border-radius: 4px;").arg(sw.hex));
        QColor col(sw.hex);
        connect(swBtn, &QPushButton::clicked, this, [this, col]() {
            onPaletteColorClicked(col);
        });
        pLayout->addWidget(swBtn);
    }

    pLayout->addStretch();

    auto *paintSelectedBtn = makeActionBtn(tr("Paint Selected"), this, true);
    connect(paintSelectedBtn, &QPushButton::clicked, this, &PerKeyStudioDialog::onPaintSelectedClicked);
    pLayout->addWidget(paintSelectedBtn);

    auto *fillAllBtn = makeActionBtn(tr("Fill All Keys"), this);
    connect(fillAllBtn, &QPushButton::clicked, this, &PerKeyStudioDialog::onFillAllClicked);
    pLayout->addWidget(fillAllBtn);

    auto *rootLayout = qobject_cast<QVBoxLayout *>(layout());
    if (rootLayout) {
        rootLayout->addWidget(paletteBox);
    }
}

void PerKeyStudioDialog::loadLayoutPresets() {
    m_layoutPresets.clear();
    const QList<KeyboardLayoutPreset> all = KeyboardLayoutStore::loadAllPresets();
    for (const auto &preset : all) {
        m_layoutPresets.insert(preset.name, preset);
    }

    QString active = KeyboardLayoutStore::activePresetName();
    if (!m_layoutPresets.contains(active)) {
        active = KeyboardLayoutStore::defaultPresetName();
    }

    refreshLayoutCombo(active);
    selectLayoutPreset(active, false);
}

void PerKeyStudioDialog::refreshLayoutCombo(const QString &selectName) {
    m_ignoringLayoutComboChange = true;
    m_layoutCombo->clear();

    for (const QString &builtIn : KeyboardLayoutStore::builtInPresetNames()) {
        if (m_layoutPresets.contains(builtIn)) {
            m_layoutCombo->addItem(builtIn);
        }
    }
    for (auto it = m_layoutPresets.constBegin(); it != m_layoutPresets.constEnd(); ++it) {
        if (!it.value().isBuiltIn) {
            m_layoutCombo->addItem(it.key());
        }
    }

    const int idx = m_layoutCombo->findText(selectName);
    m_layoutCombo->setCurrentIndex(idx >= 0 ? idx : 0);
    m_ignoringLayoutComboChange = false;
}

bool PerKeyStudioDialog::selectLayoutPreset(const QString &presetName, bool promptIfDirty) {
    if (!m_layoutPresets.contains(presetName)) {
        return false;
    }

    if (promptIfDirty && m_layoutDirty && presetName != m_activeLayoutName) {
        const auto res = QMessageBox::question(
            this,
            tr("Unsaved Layout Changes"),
            tr("Save changes to layout '%1' before switching presets?").arg(m_activeLayoutName),
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
        if (res == QMessageBox::Cancel) {
            m_ignoringLayoutComboChange = true;
            m_layoutCombo->setCurrentText(m_activeLayoutName);
            m_ignoringLayoutComboChange = false;
            return false;
        }
        if (res == QMessageBox::Save) {
            onSaveLayoutClicked();
        }
    }

    m_activeLayoutName = presetName;
    KeyboardLayoutStore::setActivePresetName(presetName);

    const KeyboardLayoutPreset &preset = m_layoutPresets[presetName];
    const QMap<int, QColor> existingColors = currentKeyColorsMap();
    m_keyboardCanvas->setLayoutKeys(preset.keys, existingColors);
    m_keyboardCanvas->setSnapStep(preset.snapGrid);
    m_keyboardCanvas->setKeyGap(preset.keyGap);
    syncSnapStepControls(preset.snapGrid);
    if (m_keyGapSpin) {
        const QSignalBlocker blocker(m_keyGapSpin);
        m_keyGapSpin->setValue(preset.keyGap);
    }

    setLayoutDirty(false);
    updateLayoutActionButtons();

    if (m_modeCombo && m_modeCombo->count() > 0 && !m_modeCombo->currentText().isEmpty()) {
        applyModeColors(m_modeCombo->currentText());
    }
    if (m_statusLabel) {
        m_statusLabel->setText(tr("Loaded layout preset: %1 (%2 keys)").arg(presetName).arg(preset.keys.size()));
    }
    return true;
}

void PerKeyStudioDialog::setEditLayoutMode(bool enabled) {
    if (m_editLayoutBtn && m_editLayoutBtn->isChecked() != enabled) {
        m_editLayoutBtn->setChecked(enabled);
    } else {
        onEditLayoutToggled(enabled);
    }
}

void PerKeyStudioDialog::onEditLayoutToggled(bool enabled) {
    m_keyboardCanvas->setEditMode(enabled);
    m_layoutEditBar->setVisible(enabled);
    m_keyboardBox->setTitle(
        enabled
            ? tr("Layout Editor Mode (Drag keys to move • Shift+Drag = 0.01u • Ctrl+Wheel = Zoom • Right-click key/grid)")
            : tr("Physical Keyboard Layout (Click/drag keys to select • Ctrl+Wheel to zoom)"));
    syncInspectorFromKey(primaryEditableKey());
    updateLayoutActionButtons();
}

void PerKeyStudioDialog::onLayoutPresetChanged(int index) {
    if (m_ignoringLayoutComboChange || index < 0) return;
    const QString name = m_layoutCombo->itemText(index);
    if (name == m_activeLayoutName) return;
    selectLayoutPreset(name, true);
}

void PerKeyStudioDialog::onSaveLayoutClicked() {
    if (m_activeLayoutName.isEmpty()) return;
    if (KeyboardLayoutStore::builtInPresetNames().contains(m_activeLayoutName)) {
        onSaveLayoutAsClicked();
        return;
    }
    saveLayoutPresetAs(m_activeLayoutName);
}

void PerKeyStudioDialog::onSaveLayoutAsClicked() {
    const QString suggestion = KeyboardLayoutStore::builtInPresetNames().contains(m_activeLayoutName)
                                   ? QString("%1 (Custom)").arg(m_activeLayoutName)
                                   : m_activeLayoutName;

    bool ok = false;
    QString newName = QInputDialog::getText(
        this,
        tr("Save Laptop Layout Preset"),
        tr("Enter a name for this physical keyboard layout preset:"),
        QLineEdit::Normal,
        suggestion,
        &ok);
    if (!ok || newName.trimmed().isEmpty()) return;
    newName = newName.trimmed();
    if (KeyboardLayoutStore::builtInPresetNames().contains(newName)) {
        QMessageBox::warning(this, tr("Reserved Name"),
                             tr("Built-in layout preset names cannot be overwritten. Please choose a different name."));
        return;
    }

    saveLayoutPresetAs(newName);
}

bool PerKeyStudioDialog::saveLayoutPresetAs(const QString &presetName) {
    const QString trimmed = presetName.trimmed();
    if (trimmed.isEmpty() || KeyboardLayoutStore::builtInPresetNames().contains(trimmed)) {
        return false;
    }

    KeyboardLayoutPreset preset;
    preset.name = trimmed;
    preset.isBuiltIn = false;
    preset.snapGrid = m_keyboardCanvas->snapStep();
    preset.keyGap = m_keyboardCanvas->keyGap();
    preset.keys = m_keyboardCanvas->layoutKeys();

    if (!KeyboardLayoutStore::saveCustomPreset(preset)) {
        return false;
    }

    m_layoutPresets.insert(trimmed, preset);
    m_activeLayoutName = trimmed;
    KeyboardLayoutStore::setActivePresetName(trimmed);
    refreshLayoutCombo(trimmed);
    setLayoutDirty(false);
    updateLayoutActionButtons();

    if (m_statusLabel) {
        m_statusLabel->setText(tr("Saved layout preset '%1' (%2 keys).").arg(trimmed).arg(preset.keys.size()));
    }
    return true;
}

void PerKeyStudioDialog::onDeleteLayoutClicked() {
    deleteLayoutPreset(m_activeLayoutName, true);
}

bool PerKeyStudioDialog::deleteLayoutPreset(const QString &presetName, bool confirm) {
    if (KeyboardLayoutStore::builtInPresetNames().contains(presetName) || !m_layoutPresets.contains(presetName)) {
        if (confirm) {
            QMessageBox::information(this, tr("Cannot Delete"),
                                     tr("Built-in layout presets cannot be deleted."));
        }
        return false;
    }

    if (confirm) {
        const auto res = QMessageBox::question(
            this,
            tr("Delete Layout Preset"),
            tr("Delete custom keyboard layout preset '%1'?").arg(presetName),
            QMessageBox::Yes | QMessageBox::No);
        if (res != QMessageBox::Yes) return false;
    }

    KeyboardLayoutStore::deleteCustomPreset(presetName);
    m_layoutPresets.remove(presetName);
    m_layoutDirty = false;

    const QString fallback = KeyboardLayoutStore::defaultPresetName();
    refreshLayoutCombo(fallback);
    selectLayoutPreset(fallback, false);
    if (m_statusLabel) {
        m_statusLabel->setText(tr("Deleted layout preset '%1'.").arg(presetName));
    }
    return true;
}

void PerKeyStudioDialog::onExportLayoutClicked() {
    KeyboardLayoutPreset preset;
    preset.name = m_activeLayoutName;
    preset.snapGrid = m_keyboardCanvas->snapStep();
    preset.keyGap = m_keyboardCanvas->keyGap();
    preset.keys = m_keyboardCanvas->layoutKeys();

    const QString filePath = QFileDialog::getSaveFileName(
        this,
        tr("Export Keyboard Layout Preset"),
        QString("%1.json").arg(m_activeLayoutName).replace(' ', '_'),
        tr("JSON Files (*.json)"));
    if (filePath.isEmpty()) return;

    QString err;
    if (!KeyboardLayoutStore::exportPresetToFile(preset, filePath, &err)) {
        QMessageBox::warning(this, tr("Export Failed"), tr("Could not export layout preset: %1").arg(err));
        return;
    }
    if (m_statusLabel) {
        m_statusLabel->setText(tr("Exported layout preset to %1").arg(filePath));
    }
}

void PerKeyStudioDialog::onImportLayoutClicked() {
    const QString filePath = QFileDialog::getOpenFileName(
        this,
        tr("Import Keyboard Layout Preset"),
        QString(),
        tr("JSON Files (*.json)"));
    if (filePath.isEmpty()) return;

    KeyboardLayoutPreset imported;
    QString err;
    if (!KeyboardLayoutStore::importPresetFromFile(filePath, imported, &err)) {
        QMessageBox::warning(this, tr("Import Failed"), tr("Could not import layout preset: %1").arg(err));
        return;
    }

    QString name = imported.name.isEmpty() ? tr("Imported Laptop Layout") : imported.name;
    if (KeyboardLayoutStore::builtInPresetNames().contains(name)) {
        name += tr(" (Imported)");
    }

    bool ok = false;
    name = QInputDialog::getText(
        this,
        tr("Name Imported Layout Preset"),
        tr("Enter a preset name for this imported keyboard layout:"),
        QLineEdit::Normal,
        name,
        &ok);
    if (!ok || name.trimmed().isEmpty()) return;
    name = name.trimmed();
    if (KeyboardLayoutStore::builtInPresetNames().contains(name)) {
        name += tr(" (Custom)");
    }

    imported.name = name;
    imported.isBuiltIn = false;
    if (!KeyboardLayoutStore::saveCustomPreset(imported)) return;

    m_layoutPresets.insert(name, imported);
    m_layoutDirty = false;
    refreshLayoutCombo(name);
    selectLayoutPreset(name, false);
}

bool PerKeyStudioDialog::addKeyToLayout(const KeyDefinition &def) {
    if (!m_keyboardCanvas) return false;
    auto *btn = m_keyboardCanvas->addKey(def, m_currentColor);
    if (!btn) return false;
    triggerLivePreviewIfEnabled();
    syncInspectorFromKey(btn);
    return true;
}

void PerKeyStudioDialog::onAddKeyClicked() {
    const QPointF pt = m_keyboardCanvas->suggestNextKeyPosition();
    openKeyEditorForNewKey(pt.x(), pt.y());
}

void PerKeyStudioDialog::onAddKeyAt(double x, double y) {
    openKeyEditorForNewKey(x, y);
}

void PerKeyStudioDialog::openKeyEditorForNewKey(double x, double y) {
    KeyDefinition initial;
    initial.x = x;
    initial.y = y;
    initial.unitWidth = 1.0;
    initial.unitHeight = 1.0;
    initial.groupFlags = GroupNav;
    initial.msiCode = 74;
    initial.label = QStringLiteral("HOME");

    KeyEditorDialog dlg(true,
                        m_keyboardCanvas->layoutKeys(),
                        initial,
                        m_controller,
                        currentKeyColorsMap(),
                        this);
    if (dlg.exec() == QDialog::Accepted) {
        const KeyDefinition created = dlg.resultDefinition();
        addKeyToLayout(created);
        if (m_statusLabel) {
            m_statusLabel->setText(tr("Added key '%1' (MSI %2) at X=%3u, Y=%4u.")
                                       .arg(created.label)
                                       .arg(created.msiCode)
                                       .arg(QString::number(created.x, 'f', 2))
                                       .arg(QString::number(created.y, 'f', 2)));
        }
    } else {
        triggerLivePreviewIfEnabled();
    }
}

void PerKeyStudioDialog::onEditSelectedKeyClicked() {
    if (KeyCapButton *key = primaryEditableKey()) {
        openKeyEditorForKey(key);
    }
}

void PerKeyStudioDialog::onEditSpecificKey(KeyCapButton *key) {
    openKeyEditorForKey(key);
}

void PerKeyStudioDialog::openKeyEditorForKey(KeyCapButton *key) {
    if (!key) return;

    KeyEditorDialog dlg(false,
                        m_keyboardCanvas->layoutKeys(),
                        key->definition(),
                        m_controller,
                        currentKeyColorsMap(),
                        this);
    if (dlg.exec() == QDialog::Accepted) {
        const KeyDefinition updated = dlg.resultDefinition();
        m_keyboardCanvas->updateKeyDefinition(key->keyId(), updated);
        syncInspectorFromKey(key);
        triggerLivePreviewIfEnabled();
        if (m_statusLabel) {
            m_statusLabel->setText(tr("Updated key '%1' (MSI %2).").arg(updated.label).arg(updated.msiCode));
        }
    } else {
        triggerLivePreviewIfEnabled();
    }
}

void PerKeyStudioDialog::onDuplicateSpecificKey(KeyCapButton *key) {
    if (!key) return;
    KeyDefinition copy = key->definition();
    copy.id.clear();
    copy.x += copy.unitWidth + 0.25;
    addKeyToLayout(copy);
}

void PerKeyStudioDialog::onRemoveSelectedKeysClicked() {
    QStringList ids;
    for (auto *key : m_keyboardCanvas->allKeys()) {
        if (key->isSelected()) {
            ids.append(key->keyId());
        }
    }
    if (ids.isEmpty()) return;
    if (ids.size() >= m_keyboardCanvas->allKeys().size()) {
        QMessageBox::warning(this, tr("Cannot Remove All Keys"),
                             tr("A keyboard layout must keep at least one key."));
        return;
    }
    const int removed = m_keyboardCanvas->removeKeysById(ids);
    if (removed > 0) {
        triggerLivePreviewIfEnabled();
        if (m_statusLabel) {
            m_statusLabel->setText(tr("Removed %1 key(s) from layout.").arg(removed));
        }
    }
}

void PerKeyStudioDialog::onRemoveSpecificKey(KeyCapButton *key) {
    if (!key) return;
    if (m_keyboardCanvas->allKeys().size() <= 1) {
        QMessageBox::warning(this, tr("Cannot Remove Last Key"),
                             tr("A keyboard layout must keep at least one key."));
        return;
    }
    const QString label = key->label();
    if (m_keyboardCanvas->removeKeysById({key->keyId()}) > 0) {
        triggerLivePreviewIfEnabled();
        if (m_statusLabel) {
            m_statusLabel->setText(tr("Removed key '%1' from layout.").arg(label));
        }
    }
}

void PerKeyStudioDialog::onResetLayoutClicked() {
    selectLayoutPreset(m_activeLayoutName, false);
}

void PerKeyStudioDialog::onSnapToggled(bool enabled) {
    m_keyboardCanvas->setSnapEnabled(enabled);
    if (m_snapStepCombo) {
        m_snapStepCombo->setEnabled(enabled);
    }
}

void PerKeyStudioDialog::syncSnapStepControls(double step) {
    if (m_snapStepCombo) {
        const QSignalBlocker blocker(m_snapStepCombo);
        int bestIdx = 1;
        double bestDiff = 999.0;
        for (int i = 0; i < m_snapStepCombo->count(); ++i) {
            const double diff = std::abs(m_snapStepCombo->itemData(i).toDouble() - step);
            if (diff < bestDiff) {
                bestDiff = diff;
                bestIdx = i;
            }
        }
        m_snapStepCombo->setCurrentIndex(bestIdx);
    }
    const double spinStep = std::clamp(step, 0.01, 1.0);
    if (m_posXSpin) m_posXSpin->setSingleStep(spinStep);
    if (m_posYSpin) m_posYSpin->setSingleStep(spinStep);
    if (m_widthSpin) m_widthSpin->setSingleStep(spinStep);
    if (m_heightSpin) m_heightSpin->setSingleStep(spinStep);
}

void PerKeyStudioDialog::onSnapStepComboChanged(int index) {
    if (!m_snapStepCombo || index < 0) return;
    const double step = m_snapStepCombo->itemData(index).toDouble();
    m_keyboardCanvas->setSnapStep(step);
    syncSnapStepControls(step);
    setLayoutDirty(true);
}

void PerKeyStudioDialog::onKeyGapSpinChanged(double value) {
    m_keyboardCanvas->setKeyGap(value);
    setLayoutDirty(true);
}

void PerKeyStudioDialog::applyZoomPreservingViewport(double newZoom, const QPointF &viewportAnchor) {
    if (!m_keyboardCanvas || !m_canvasScrollArea) return;
    const double oldUnit = std::max(1.0, m_keyboardCanvas->unitPixels());
    const double oldOriginX = m_keyboardCanvas->originX();
    const double oldOriginY = m_keyboardCanvas->originY();
    QScrollBar *hbar = m_canvasScrollArea->horizontalScrollBar();
    QScrollBar *vbar = m_canvasScrollArea->verticalScrollBar();
    const double contentX = (hbar ? hbar->value() : 0) + viewportAnchor.x();
    const double contentY = (vbar ? vbar->value() : 0) + viewportAnchor.y();
    const double logicalX = (contentX - oldOriginX) / oldUnit;
    const double logicalY = (contentY - oldOriginY) / oldUnit;

    m_keyboardCanvas->setZoomFactor(newZoom);
    const QSize targetSize = m_keyboardCanvas->minimumSizeHint().expandedTo(
        m_canvasScrollArea->maximumViewportSize());
    m_keyboardCanvas->resize(targetSize);

    const double newUnit = m_keyboardCanvas->unitPixels();
    const double newOriginX = m_keyboardCanvas->originX();
    const double newOriginY = m_keyboardCanvas->originY();
    if (hbar) {
        hbar->setValue(qRound(newOriginX + logicalX * newUnit - viewportAnchor.x()));
    }
    if (vbar) {
        vbar->setValue(qRound(newOriginY + logicalY * newUnit - viewportAnchor.y()));
    }
}

void PerKeyStudioDialog::onZoomInClicked() {
    const QPointF center(
        m_canvasScrollArea ? m_canvasScrollArea->viewport()->width() * 0.5 : 0.0,
        m_canvasScrollArea ? m_canvasScrollArea->viewport()->height() * 0.5 : 0.0);
    applyZoomPreservingViewport(m_keyboardCanvas->zoomFactor() * 1.25, center);
}

void PerKeyStudioDialog::onZoomOutClicked() {
    const QPointF center(
        m_canvasScrollArea ? m_canvasScrollArea->viewport()->width() * 0.5 : 0.0,
        m_canvasScrollArea ? m_canvasScrollArea->viewport()->height() * 0.5 : 0.0);
    applyZoomPreservingViewport(m_keyboardCanvas->zoomFactor() / 1.25, center);
}

void PerKeyStudioDialog::onZoomResetClicked() {
    m_keyboardCanvas->resetZoom();
}

void PerKeyStudioDialog::onCanvasZoomChanged(double factor) {
    if (m_zoomResetBtn) {
        m_zoomResetBtn->setText(QString("%1%").arg(qRound(factor * 100.0)));
    }
}

void PerKeyStudioDialog::onActiveKeyChanged(KeyCapButton *key) {
    syncInspectorFromKey(key);
    updateLayoutActionButtons();
}

void PerKeyStudioDialog::syncInspectorFromKey(KeyCapButton *key) {
    if (!m_inspectorKeyLabel) return;
    m_updatingInspector = true;
    const bool hasKey = (key != nullptr);
    m_inspectorMsiSpin->setEnabled(hasKey);
    m_posXSpin->setEnabled(hasKey);
    m_posYSpin->setEnabled(hasKey);
    m_widthSpin->setEnabled(hasKey);
    m_heightSpin->setEnabled(hasKey);

    if (hasKey) {
        m_inspectorKeyLabel->setText(tr("Selected: %1").arg(key->label()));
        m_inspectorMsiSpin->setValue(key->msiCode());
        m_posXSpin->setValue(key->posX());
        m_posYSpin->setValue(key->posY());
        m_widthSpin->setValue(key->unitWidth());
        m_heightSpin->setValue(key->unitHeight());
    } else {
        m_inspectorKeyLabel->setText(tr("Selected Key: None"));
        m_inspectorMsiSpin->setValue(0);
        m_posXSpin->setValue(0.0);
        m_posYSpin->setValue(0.0);
        m_widthSpin->setValue(1.0);
        m_heightSpin->setValue(1.0);
    }
    m_updatingInspector = false;
}

void PerKeyStudioDialog::onKeyInspectorSpinChanged() {
    if (m_updatingInspector) return;
    KeyCapButton *key = primaryEditableKey();
    if (!key) return;
    KeyDefinition def = key->definition();
    def.msiCode = m_inspectorMsiSpin->value();
    def.x = m_posXSpin->value();
    def.y = m_posYSpin->value();
    def.unitWidth = m_widthSpin->value();
    def.unitHeight = m_heightSpin->value();
    m_keyboardCanvas->updateKeyDefinition(key->keyId(), def);
}

void PerKeyStudioDialog::onCanvasLayoutChanged() {
    setLayoutDirty(true);
    updateLayoutActionButtons();
}

void PerKeyStudioDialog::setLayoutDirty(bool dirty) {
    m_layoutDirty = dirty;
    if (m_saveLayoutBtn) {
        m_saveLayoutBtn->setText(dirty ? tr("Save Layout*") : tr("Save Layout"));
    }
}

void PerKeyStudioDialog::updateLayoutActionButtons() {
    const bool isBuiltIn = KeyboardLayoutStore::builtInPresetNames().contains(m_activeLayoutName);
    if (m_deleteLayoutBtn) {
        m_deleteLayoutBtn->setEnabled(!isBuiltIn);
    }

    const bool hasEditableKey = (primaryEditableKey() != nullptr);
    if (m_editKeyBtn) m_editKeyBtn->setEnabled(hasEditableKey);
    if (m_duplicateKeyBtn) m_duplicateKeyBtn->setEnabled(hasEditableKey);

    int selectedCount = 0;
    for (const auto *k : m_keyboardCanvas->allKeys()) {
        if (k->isSelected()) ++selectedCount;
    }
    if (m_removeKeyBtn) {
        m_removeKeyBtn->setEnabled(selectedCount > 0 && selectedCount < m_keyboardCanvas->allKeys().size());
    }
}

KeyCapButton *PerKeyStudioDialog::primaryEditableKey() const {
    if (KeyCapButton *active = m_keyboardCanvas->activeKey()) {
        return active;
    }
    for (auto *k : m_keyboardCanvas->allKeys()) {
        if (k->isSelected()) return k;
    }
    return nullptr;
}

void PerKeyStudioDialog::setCurrentColor(const QColor &color) {
    if (!color.isValid()) return;
    m_currentColor = color;
    const QString hex = color.name(QColor::HexRgb).toUpper();
    m_currentColorChip->setStyleSheet(QString("background-color: %1; border: 1px solid #777; border-radius: 4px;").arg(hex));
    m_currentColorHex->setText(hex);
    m_currentColorHex->setStyleSheet("font-weight: bold; min-width: 60px;");
}

void PerKeyStudioDialog::onPickCustomColorClicked() {
    const QColor col = QColorDialog::getColor(m_currentColor, this, tr("Select Key Color"));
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
    updateLayoutActionButtons();
}

void PerKeyStudioDialog::onClearSelectionClicked() {
    for (auto *key : m_keyboardCanvas->allKeys()) {
        key->setSelected(false);
    }
    updateSelectionCountLabel();
    syncInspectorFromKey(nullptr);
    updateLayoutActionButtons();
}

void PerKeyStudioDialog::onInvertSelectionClicked() {
    for (auto *key : m_keyboardCanvas->allKeys()) {
        key->setSelected(!key->isSelected());
    }
    updateSelectionCountLabel();
    updateLayoutActionButtons();
}

void PerKeyStudioDialog::onSelectGroupClicked(int groupFlags) {
    for (auto *key : m_keyboardCanvas->allKeys()) {
        if (key->groupFlags() & groupFlags) {
            key->setSelected(true);
        }
    }
    updateSelectionCountLabel();
    updateLayoutActionButtons();
}

void PerKeyStudioDialog::updateSelectionCountLabel() {
    int count = 0;
    for (auto *key : m_keyboardCanvas->allKeys()) {
        if (key->isSelected()) ++count;
    }
    m_selectionCountLabel->setText(tr("%1 keys selected").arg(count));
    updateLayoutActionButtons();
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
    for (const auto &name : KeyboardLayoutStore::customColorModeNames()) {
        if (m_modeCombo->findText(name) == -1) {
            m_modeCombo->addItem(name);
        }
    }

    QSettings s(Settings::storageName());
    QString active = s.value("KeyboardStudio/ActiveMode", "Default Violet").toString();
    for (const auto &p : PRESET_NAMES) {
        if (active.contains(p) || p.contains(active)) {
            active = p;
            break;
        }
    }
    const int idx = m_modeCombo->findText(active);
    m_modeCombo->setCurrentIndex(idx != -1 ? idx : 0);
    applyModeColors(m_modeCombo->currentText());
}

void PerKeyStudioDialog::applyModeColors(const QString &modeName) {
    const QMap<int, QColor> resolved = KeyboardLayoutStore::resolveColorMode(
        modeName, m_keyboardCanvas->layoutKeys());
    for (auto *key : m_keyboardCanvas->allKeys()) {
        if (resolved.contains(key->msiCode())) {
            key->setColor(resolved.value(key->msiCode()));
        }
    }
    triggerLivePreviewIfEnabled();
}

void PerKeyStudioDialog::onModeChanged(int index) {
    if (index >= 0) {
        const QString name = m_modeCombo->itemText(index);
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

    saveColorModeAs(name, true);
}

void PerKeyStudioDialog::onSaveModeClicked() {
    QString currentName = m_modeCombo->currentText();
    if (currentName.isEmpty()) return;

    if (PRESET_NAMES.contains(currentName)) {
        bool ok = false;
        QString newName = QInputDialog::getText(
            this,
            tr("Save Custom Mode"),
            tr("Built-in presets cannot be overwritten. Enter a name to save as a custom Effect Mode:"),
            QLineEdit::Normal,
            currentName + " (Custom)",
            &ok);
        if (!ok || newName.trimmed().isEmpty()) return;
        currentName = newName.trimmed();
    }

    saveColorModeAs(currentName, true);
}

bool PerKeyStudioDialog::saveColorModeAs(const QString &modeName, bool activateEffectMode) {
    const QString trimmed = modeName.trimmed();
    if (trimmed.isEmpty()) return false;

    const bool isCustom = !PRESET_NAMES.contains(trimmed);
    saveCurrentProfileToSettings(trimmed, isCustom, activateEffectMode);

    {
        const QSignalBlocker blocker(m_modeCombo);
        if (m_modeCombo->findText(trimmed) == -1) {
            m_modeCombo->addItem(trimmed);
        }
        m_modeCombo->setCurrentText(trimmed);
    }

    if (activateEffectMode && m_controller) {
        m_controller->applyCustomProfile(currentKeyColorsMap(), true);
    }
    if (m_statusLabel) {
        m_statusLabel->setText(
            activateEffectMode
                ? tr("Saved mode '%1' and applied to Effect Modes.").arg(trimmed)
                : tr("Mode '%1' saved successfully.").arg(trimmed));
    }
    return true;
}

void PerKeyStudioDialog::saveCurrentProfileToSettings(const QString &modeName,
                                                      bool registerCustom,
                                                      bool activateEffect) {
    KeyboardLayoutStore::saveColorModeProfile(modeName, currentKeyColorsMap(), registerCustom);
    if (registerCustom) {
        emit effectModeListChanged();
    }
    if (activateEffect) {
        KeyboardLayoutStore::setActivePerKeyEffectMode(modeName);
        Settings::setValue("Keyboard/Mode", static_cast<int>(KeyboardLightingMode::Static));
        emit effectModeApplied(modeName);
    }
}

void PerKeyStudioDialog::onDeleteModeClicked() {
    deleteCustomColorMode(m_modeCombo->currentText(), true);
}

bool PerKeyStudioDialog::deleteCustomColorMode(const QString &modeName, bool confirm) {
    if (PRESET_NAMES.contains(modeName)) {
        if (confirm) {
            QMessageBox::information(this, tr("Cannot Delete"), tr("Built-in preset modes cannot be deleted."));
        }
        return false;
    }

    if (confirm) {
        const auto res = QMessageBox::question(
            this,
            tr("Delete Mode"),
            tr("Are you sure you want to delete custom mode '%1'?").arg(modeName),
            QMessageBox::Yes | QMessageBox::No);
        if (res != QMessageBox::Yes) return false;
    }

    KeyboardLayoutStore::deleteCustomColorMode(modeName);
    const int idx = m_modeCombo->findText(modeName);
    if (idx != -1) {
        m_modeCombo->removeItem(idx);
    }
    emit effectModeListChanged();
    if (m_statusLabel) {
        m_statusLabel->setText(tr("Deleted mode '%1'").arg(modeName));
    }
    return true;
}

void PerKeyStudioDialog::onApplyFirmwareClicked() {
    if (!m_controller) {
        m_statusLabel->setText(tr("Error: Controller not connected"));
        return;
    }

    const QMap<int, QColor> keyColors = currentKeyColorsMap();
    m_controller->applyCustomProfile(keyColors, true);

    const QString modeName = m_modeCombo->currentText();
    const bool isCustom = !PRESET_NAMES.contains(modeName);
    saveCurrentProfileToSettings(modeName, isCustom, true);

    m_statusLabel->setText(tr("Applied '%1' to keyboard firmware & Effect Modes (0% CPU).").arg(modeName));
    QMessageBox::information(this, tr("Firmware Saved"),
                             tr("Your per-key RGB configuration ('%1') has been written directly to the keyboard controller firmware "
                                "and set as the active Effect Mode!\n\n"
                                "It will persist with 0% CPU usage across reboots.").arg(modeName));
}
