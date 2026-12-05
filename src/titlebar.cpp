#include "titlebar.h"

#include <QApplication>
#include <QColor>
#include <QEvent>
#include <QFont>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPen>
#include <QPixmap>
#include <QScreen>
#include <QToolButton>
#include <QWindow>
#include <cmath>

namespace {

constexpr int kTitleBarHeight = 36;
constexpr QSize kButtonSize(32, 28);
constexpr QSize kIconSize(16, 16);

enum class TitleIconKind {
    SettingsGear,
    Minimize,
    Maximize,
    Restore,
    Close
};

QColor blendColor(const QColor &a, const QColor &b, qreal factor) {
    const qreal t = qBound(0.0, factor, 1.0);
    return QColor::fromRgbF(
        a.redF() + (b.redF() - a.redF()) * t,
        a.greenF() + (b.greenF() - a.greenF()) * t,
        a.blueF() + (b.blueF() - a.blueF()) * t,
        a.alphaF() + (b.alphaF() - a.alphaF()) * t);
}

QString cssRgba(const QColor &color) {
    return QStringLiteral("rgba(%1, %2, %3, %4)")
        .arg(color.red())
        .arg(color.green())
        .arg(color.blue())
        .arg(color.alpha());
}

QIcon makeTitleIcon(TitleIconKind kind, const QColor &color) {
    constexpr qreal kDpr = 2.0;
    QPixmap pm(qRound(kIconSize.width() * kDpr), qRound(kIconSize.height() * kDpr));
    pm.setDevicePixelRatio(kDpr);
    pm.fill(Qt::transparent);

    QPainter painter(&pm);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const qreal cx = kIconSize.width() / 2.0;
    const qreal cy = kIconSize.height() / 2.0;

    switch (kind) {
    case TitleIconKind::SettingsGear: {
        constexpr int kTeeth = 8;
        constexpr qreal kOuterR = 6.2;
        constexpr qreal kInnerR = 4.5;
        constexpr qreal kHoleR = 2.0;
        QPainterPath gear;
        for (int i = 0; i < kTeeth * 4; ++i) {
            const int step = i % 4;
            const qreal angle = (i * 2.0 * M_PI) / (kTeeth * 4) - M_PI / 2.0;
            const qreal r = (step == 1 || step == 2) ? kOuterR : kInnerR;
            const QPointF pt(cx + r * std::cos(angle), cy + r * std::sin(angle));
            if (i == 0) {
                gear.moveTo(pt);
            } else {
                gear.lineTo(pt);
            }
        }
        gear.closeSubpath();
        QPainterPath hole;
        hole.addEllipse(QPointF(cx, cy), kHoleR, kHoleR);
        gear = gear.subtracted(hole);
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawPath(gear);
        break;
    }
    case TitleIconKind::Minimize: {
        QPen pen(color, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        painter.setPen(pen);
        painter.drawLine(QPointF(3.5, cy), QPointF(12.5, cy));
        break;
    }
    case TitleIconKind::Maximize: {
        QPen pen(color, 1.3, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(QRectF(3.5, 3.5, 9.0, 9.0));
        break;
    }
    case TitleIconKind::Restore: {
        QPen pen(color, 1.25, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        painter.drawLine(QPointF(5.5, 5.0), QPointF(5.5, 3.0));
        painter.drawLine(QPointF(5.5, 3.0), QPointF(13.0, 3.0));
        painter.drawLine(QPointF(13.0, 3.0), QPointF(13.0, 10.5));
        painter.drawLine(QPointF(13.0, 10.5), QPointF(11.0, 10.5));
        painter.drawRect(QRectF(3.0, 5.5, 7.5, 7.5));
        break;
    }
    case TitleIconKind::Close: {
        QPen pen(color, 1.45, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        painter.setPen(pen);
        painter.drawLine(QPointF(4.0, 4.0), QPointF(12.0, 12.0));
        painter.drawLine(QPointF(12.0, 4.0), QPointF(4.0, 12.0));
        break;
    }
    }

    painter.end();

    QIcon icon;
    icon.addPixmap(pm, QIcon::Normal, QIcon::Off);
    icon.addPixmap(pm, QIcon::Active, QIcon::Off);
    return icon;
}

class EmblemWidget final : public QWidget {
public:
    explicit EmblemWidget(QWidget *parent = nullptr)
        : QWidget(parent) {
        setFixedSize(14, 14);
        setAttribute(Qt::WA_TransparentForMouseEvents);
    }

protected:
    void paintEvent(QPaintEvent *event) override {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const QPalette pal = palette();
        const QColor accent = pal.color(QPalette::Highlight);
        QColor fill = blendColor(pal.color(QPalette::Window), accent, 0.22);
        QColor border = blendColor(pal.color(QPalette::Mid), accent, 0.5);

        painter.setPen(QPen(border, 1.1));
        painter.setBrush(fill);
        painter.drawRoundedRect(QRectF(1.0, 1.0, width() - 2.0, height() - 2.0), 3.0, 3.0);

        painter.setPen(Qt::NoPen);
        painter.setBrush(accent);
        painter.drawRoundedRect(QRectF(4.5, 4.5, width() - 9.0, height() - 9.0), 1.2, 1.2);
    }
};

QToolButton *createTitleButton(QWidget *parent, const QString &objectName, const QString &toolTip) {
    auto *button = new QToolButton(parent);
    button->setObjectName(objectName);
    button->setFixedSize(kButtonSize);
    button->setIconSize(kIconSize);
    button->setAutoRaise(true);
    button->setFocusPolicy(Qt::NoFocus);
    button->setToolTip(toolTip);
    button->setAccessibleName(toolTip);
    return button;
}

} // namespace

Qt::Edges hitTestWindowEdges(const QRect &windowRect, const QPoint &globalPos, int borderWidth) {
    if (borderWidth <= 0 || !windowRect.contains(globalPos)) {
        return Qt::Edges{};
    }

    Qt::Edges edges;
    if (globalPos.x() - windowRect.left() < borderWidth) {
        edges |= Qt::LeftEdge;
    } else if (windowRect.right() - globalPos.x() < borderWidth) {
        edges |= Qt::RightEdge;
    }

    if (globalPos.y() - windowRect.top() < borderWidth) {
        edges |= Qt::TopEdge;
    } else if (windowRect.bottom() - globalPos.y() < borderWidth) {
        edges |= Qt::BottomEdge;
    }

    return edges;
}

QSize clampWindowSize(const QSize &requested, const QSize &minimum) {
    return requested.expandedTo(minimum);
}

bool shouldHideOnClose(bool closeToTrayEnabled, bool trayVisible) {
    return closeToTrayEnabled && trayVisible;
}

void applyFramelessPresetSize(QWidget *window, const QSize &targetSize) {
    if (!window) {
        return;
    }
    if (window->isMaximized() || window->isFullScreen()) {
        window->setWindowState(window->windowState() & ~(Qt::WindowMaximized | Qt::WindowFullScreen));
    }
    const QSize minimum = window->minimumSize().expandedTo(QSize(580, 480));
    window->resize(clampWindowSize(targetSize, minimum));
}

TitleBar::TitleBar(QWidget *parent)
    : QWidget(parent) {
    setObjectName(QStringLiteral("titleBar"));
    setFixedHeight(kTitleBarHeight);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    m_emblem = new EmblemWidget(this);

    m_titleLabel = new QLabel(QStringLiteral("MSI-LX"), this);
    m_titleLabel->setObjectName(QStringLiteral("titleBarTitle"));
    m_titleLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    QFont titleFont = m_titleLabel->font();
    titleFont.setBold(true);
    m_titleLabel->setFont(titleFont);

    m_devBadge = new QLabel(QStringLiteral("DEV"), this);
    m_devBadge->setObjectName(QStringLiteral("titleBarDevBadge"));
    m_devBadge->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_devBadge->setAlignment(Qt::AlignCenter);

    m_menuButton = createTitleButton(this, QStringLiteral("titleBarMenuButton"), QStringLiteral("Settings & Window Options"));
    m_minimizeButton = createTitleButton(this, QStringLiteral("titleBarMinimizeButton"), QStringLiteral("Minimize"));
    m_maximizeButton = createTitleButton(this, QStringLiteral("titleBarMaximizeButton"), QStringLiteral("Maximize"));
    m_closeButton = createTitleButton(this, QStringLiteral("titleBarCloseButton"), QStringLiteral("Close"));
    m_closeButton->installEventFilter(this);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(10, 0, 6, 0);
    layout->setSpacing(6);
    layout->addWidget(m_emblem, 0, Qt::AlignVCenter);
    layout->addWidget(m_titleLabel, 0, Qt::AlignVCenter);
    layout->addWidget(m_devBadge, 0, Qt::AlignVCenter);
    layout->addStretch(1);

    auto *buttonsLayout = new QHBoxLayout();
    buttonsLayout->setContentsMargins(0, 0, 0, 0);
    buttonsLayout->setSpacing(2);
    buttonsLayout->addWidget(m_menuButton, 0, Qt::AlignVCenter);
    buttonsLayout->addWidget(m_minimizeButton, 0, Qt::AlignVCenter);
    buttonsLayout->addWidget(m_maximizeButton, 0, Qt::AlignVCenter);
    buttonsLayout->addWidget(m_closeButton, 0, Qt::AlignVCenter);
    layout->addLayout(buttonsLayout);

    connect(m_menuButton, &QToolButton::clicked, this, &TitleBar::showMenuPopup);
    connect(m_minimizeButton, &QToolButton::clicked, this, &TitleBar::minimizeRequested);
    connect(m_maximizeButton, &QToolButton::clicked, this, &TitleBar::maximizeRestoreRequested);
    connect(m_closeButton, &QToolButton::clicked, this, &TitleBar::closeRequested);

    updateThemeStyles();
}

void TitleBar::setTitle(const QString &title) {
    m_titleLabel->setText(title);
}

void TitleBar::setMenu(QMenu *menu) {
    m_menu = menu;
}

void TitleBar::setMaximizedState(bool maximized) {
    m_maximized = maximized;
    updateMaximizeButtonState();
}

bool TitleBar::isMaximizedState() const {
    return m_maximized;
}

QToolButton *TitleBar::menuButton() const {
    return m_menuButton;
}

QToolButton *TitleBar::minimizeButton() const {
    return m_minimizeButton;
}

QToolButton *TitleBar::maximizeButton() const {
    return m_maximizeButton;
}

QToolButton *TitleBar::closeButton() const {
    return m_closeButton;
}

bool TitleBar::eventFilter(QObject *watched, QEvent *event) {
    if (watched == m_closeButton) {
        if (event->type() == QEvent::Enter) {
            m_closeHovered = true;
            updateCloseButtonIcon();
        } else if (event->type() == QEvent::Leave) {
            m_closeHovered = false;
            updateCloseButtonIcon();
        }
    }
    return QWidget::eventFilter(watched, event);
}

void TitleBar::changeEvent(QEvent *event) {
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange
        || event->type() == QEvent::StyleChange
        || event->type() == QEvent::ApplicationPaletteChange) {
        updateThemeStyles();
    }
}

void TitleBar::paintEvent(QPaintEvent *event) {
    Q_UNUSED(event);
    QPainter painter(this);
    const QPalette pal = palette();
    const QColor bg = blendColor(pal.color(QPalette::Window), pal.color(QPalette::AlternateBase), 0.65);
    painter.fillRect(rect(), bg);
    painter.setPen(QPen(pal.color(QPalette::Mid), 1));
    painter.drawLine(0, height() - 1, width() - 1, height() - 1);
}

void TitleBar::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        m_dragging = true;
        m_dragStarted = false;
        m_pressGlobalPos = event->globalPosition().toPoint();
        if (QWidget *win = window()) {
            m_windowStartPos = win->pos();
        }
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void TitleBar::mouseMoveEvent(QMouseEvent *event) {
    if (!m_dragging || !(event->buttons() & Qt::LeftButton)) {
        QWidget::mouseMoveEvent(event);
        return;
    }

    const QPoint currentGlobal = event->globalPosition().toPoint();
    if (!m_dragStarted) {
        if ((currentGlobal - m_pressGlobalPos).manhattanLength() < QApplication::startDragDistance()) {
            event->accept();
            return;
        }
        m_dragStarted = true;
        if (QWidget *win = window()) {
            if (QWindow *handle = win->windowHandle()) {
                if (handle->startSystemMove()) {
                    m_dragging = false;
                    event->accept();
                    return;
                }
            }
        }
    }

    if (QWidget *win = window()) {
        win->move(m_windowStartPos + (currentGlobal - m_pressGlobalPos));
    }
    event->accept();
}

void TitleBar::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        m_dragging = false;
        m_dragStarted = false;
    }
    QWidget::mouseReleaseEvent(event);
}

void TitleBar::mouseDoubleClickEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        emit maximizeRestoreRequested();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

void TitleBar::updateThemeStyles() {
    const QPalette pal = palette();
    const QColor windowColor = pal.color(QPalette::Window);
    const QColor textColor = pal.color(QPalette::WindowText);

    const QColor badgeBg = blendColor(windowColor, textColor, 0.08);
    const QColor badgeBorder = blendColor(windowColor, textColor, 0.24);
    const QColor badgeText = blendColor(windowColor, textColor, 0.68);

    m_devBadge->setStyleSheet(
        QStringLiteral(
            "QLabel { font-size: 9px; font-weight: 600; padding: 1px 6px;"
            " border-radius: 7px; background-color: %1; border: 1px solid %2; color: %3; }")
            .arg(cssRgba(badgeBg), cssRgba(badgeBorder), cssRgba(badgeText)));

    QColor hoverBg = textColor;
    hoverBg.setAlpha(26);
    QColor pressedBg = textColor;
    pressedBg.setAlpha(44);

    const QString normalBtnStyle = QStringLiteral(
        "QToolButton { background: transparent; border: none; border-radius: 5px; padding: 0px; }"
        "QToolButton:hover { background-color: %1; }"
        "QToolButton:pressed { background-color: %2; }")
        .arg(cssRgba(hoverBg), cssRgba(pressedBg));

    m_menuButton->setStyleSheet(normalBtnStyle);
    m_minimizeButton->setStyleSheet(normalBtnStyle);
    m_maximizeButton->setStyleSheet(normalBtnStyle);

    m_closeButton->setStyleSheet(QStringLiteral(
        "QToolButton { background: transparent; border: none; border-radius: 5px; padding: 0px; }"
        "QToolButton:hover { background-color: #C42B1C; }"
        "QToolButton:pressed { background-color: #A52317; }"));

    updateButtonIcons();
    m_emblem->update();
    update();
}

void TitleBar::updateButtonIcons() {
    const QColor iconColor = palette().color(QPalette::WindowText);
    m_menuButton->setIcon(makeTitleIcon(TitleIconKind::SettingsGear, iconColor));
    m_minimizeButton->setIcon(makeTitleIcon(TitleIconKind::Minimize, iconColor));
    updateMaximizeButtonState();
    updateCloseButtonIcon();
}

void TitleBar::updateMaximizeButtonState() {
    const QColor iconColor = palette().color(QPalette::WindowText);
    m_maximizeButton->setIcon(makeTitleIcon(
        m_maximized ? TitleIconKind::Restore : TitleIconKind::Maximize, iconColor));
    const QString tip = m_maximized ? QStringLiteral("Restore") : QStringLiteral("Maximize");
    m_maximizeButton->setToolTip(tip);
    m_maximizeButton->setAccessibleName(tip);
}

void TitleBar::updateCloseButtonIcon() {
    const QColor iconColor = m_closeHovered
        ? QColor(QStringLiteral("#FFFFFF"))
        : palette().color(QPalette::WindowText);
    m_closeButton->setIcon(makeTitleIcon(TitleIconKind::Close, iconColor));
}

void TitleBar::showMenuPopup() {
    if (!m_menu) {
        return;
    }

    m_menu->ensurePolished();
    const QSize menuSize = m_menu->sizeHint();
    const QPoint bottomRight = m_menuButton->mapToGlobal(
        QPoint(m_menuButton->width(), m_menuButton->height()));
    QPoint popupPos(bottomRight.x() - menuSize.width(), bottomRight.y());

    if (QScreen *screen = QGuiApplication::screenAt(bottomRight)) {
        const QRect avail = screen->availableGeometry();
        if (popupPos.x() + menuSize.width() > avail.right() + 1) {
            popupPos.setX(avail.right() - menuSize.width() + 1);
        }
        if (popupPos.x() < avail.left()) {
            popupPos.setX(avail.left());
        }
        if (popupPos.y() + menuSize.height() > avail.bottom() + 1) {
            const QPoint topRight = m_menuButton->mapToGlobal(QPoint(m_menuButton->width(), 0));
            popupPos.setY(topRight.y() - menuSize.height());
        }
        if (popupPos.y() < avail.top()) {
            popupPos.setY(avail.top());
        }
    }

    m_menu->exec(popupPos);
}
