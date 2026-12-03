#ifndef FANCURVEWIDGET_H
#define FANCURVEWIDGET_H

#include <QWidget>
#include <QVector>
#include <QPoint>
#include <QPointF>
#include <QPainterPath>

class FanCurveWidget : public QWidget {
    Q_OBJECT
public:
    explicit FanCurveWidget(QWidget *parent = nullptr);

    void setPoints(const QVector<int> &speeds, const QVector<int> &temps);
    QVector<int> getSpeeds() const;
    QVector<int> getTemps() const;
    void setLiveStatus(int tempC, int targetSpeed, int actualRpm);
    void clearLiveStatus();
    static int evaluateCurve(const QVector<int> &speeds, const QVector<int> &temps, double tempC);

    QSize minimumSizeHint() const override;
    QSize sizeHint() const override;

signals:
    void curveChanged();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    struct CubicSegment {
        QPointF p0;
        QPointF c1;
        QPointF c2;
        QPointF p1;
    };

    static constexpr int kPoints = 7;
    static constexpr int kTempMin = 0;
    static constexpr int kTempMax = 100;
    static constexpr int kSpeedMin = 0;
    static constexpr int kSpeedMax = 150;
    static constexpr int kPadLeft = 46;
    static constexpr int kPadRight = 18;
    static constexpr int kPadTop = 26;
    static constexpr int kPadBottom = 56;
    static constexpr int kDotR = 6;

    QVector<int> m_speeds;
    QVector<int> m_temps;
    int m_dragging = -1;
    int m_hovered = -1;
    int m_selected = -1;
    bool m_cursorInChart = false;
    QPointF m_cursorPos;
    int m_liveTemp = -1;
    int m_liveSpeed = -1;
    int m_liveRpm = -1;

    QPointF toCanvas(double temp, double speed) const;
    QPoint fromCanvas(QPointF p) const;
    QRectF chartRect() const;
    QRectF cellRect(int index) const;
    int hitTestDot(QPointF pos) const;
    int hitTestCell(QPointF pos) const;
    int activePointIndex() const;
    void setPointTempClamped(int index, int newTemp);
    QVector<CubicSegment> buildCurveSegments() const;
    QPointF evaluateCurveAtX(double canvasX, const QVector<CubicSegment> &segments) const;
};

#endif
