#ifndef MSI_LX_TITLEBAR_H
#define MSI_LX_TITLEBAR_H

#include <QPoint>
#include <QPointer>
#include <QRect>
#include <QSize>
#include <QString>
#include <QWidget>

class QLabel;
class QMenu;
class QToolButton;

Qt::Edges hitTestWindowEdges(const QRect &windowRect, const QPoint &globalPos, int borderWidth = 4);
QSize clampWindowSize(const QSize &requested, const QSize &minimum = QSize(580, 480));
bool shouldHideOnClose(bool closeToTrayEnabled, bool trayVisible);
void applyFramelessPresetSize(QWidget *window, const QSize &targetSize);

class TitleBar : public QWidget {
    Q_OBJECT

public:
    explicit TitleBar(QWidget *parent = nullptr);

    void setTitle(const QString &title);
    void setMenu(QMenu *menu);
    void setMaximizedState(bool maximized);
    bool isMaximizedState() const;

    QToolButton *menuButton() const;
    QToolButton *minimizeButton() const;
    QToolButton *maximizeButton() const;
    QToolButton *closeButton() const;

signals:
    void minimizeRequested();
    void maximizeRestoreRequested();
    void closeRequested();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void changeEvent(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;

private:
    void updateThemeStyles();
    void updateButtonIcons();
    void updateMaximizeButtonState();
    void updateCloseButtonIcon();
    void showMenuPopup();

    QWidget *m_emblem = nullptr;
    QLabel *m_titleLabel = nullptr;
    QLabel *m_devBadge = nullptr;

    QToolButton *m_menuButton = nullptr;
    QToolButton *m_minimizeButton = nullptr;
    QToolButton *m_maximizeButton = nullptr;
    QToolButton *m_closeButton = nullptr;

    QPointer<QMenu> m_menu;
    bool m_maximized = false;
    bool m_closeHovered = false;
    bool m_dragging = false;
    bool m_dragStarted = false;
    QPoint m_pressGlobalPos;
    QPoint m_windowStartPos;
};

#endif
