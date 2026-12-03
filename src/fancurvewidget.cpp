#include "fancurvewidget.h"

#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QKeyEvent>
#include <QFontMetrics>
#include <QLinearGradient>
#include <algorithm>
#include <cmath>

namespace {

struct DataCubicSegment {
    double t0;
    double s0;
    double c1s;
    double c2s;
    double t1;
    double s1;
};

QVector<DataCubicSegment> buildDataSplineSegments(const QVector<int> &speeds, const QVector<int> &temps, int maxTemp, int maxSpeed)
{
    if (speeds.size() != 7 || temps.size() != 6)
        return {};

    struct Knot {
        double t;
        double s;
    };

    QVector<Knot> pts;
    pts.reserve(8);
    pts.push_back({0.0, static_cast<double>(qBound(0, speeds[0], maxSpeed))});
    int prevT = 0;
    for (int i = 0; i < 6; ++i) {
        int t = qBound(1, temps[i], maxTemp);
        if (t < prevT)
            t = prevT;
        prevT = t;
        pts.push_back({static_cast<double>(t), static_cast<double>(qBound(0, speeds[i + 1], maxSpeed))});
    }

    const bool hasPlateau = (pts.last().t < static_cast<double>(maxTemp));
    if (hasPlateau)
        pts.push_back({static_cast<double>(maxTemp), pts.last().s});

    const int n = pts.size();
    QVector<double> dt(n - 1, 0.0);
    QVector<double> delta(n - 1, 0.0);
    for (int i = 0; i < n - 1; ++i) {
        dt[i] = pts[i + 1].t - pts[i].t;
        if (dt[i] > 1e-6)
            delta[i] = (pts[i + 1].s - pts[i].s) / dt[i];
    }

    QVector<double> m(n, 0.0);
    m[0] = 0.0;
    m[n - 1] = hasPlateau ? 0.0 : delta[n - 2];

    for (int i = 1; i < n - 1; ++i) {
        if (dt[i - 1] <= 1e-6 || dt[i] <= 1e-6 ||
            std::abs(delta[i - 1]) <= 1e-9 || std::abs(delta[i]) <= 1e-9 ||
            (delta[i - 1] > 0.0) != (delta[i] > 0.0)) {
            m[i] = 0.0;
        } else {
            double w1 = 2.0 * dt[i] + dt[i - 1];
            double w2 = dt[i] + 2.0 * dt[i - 1];
            m[i] = (w1 + w2) / (w1 / delta[i - 1] + w2 / delta[i]);
        }
    }

    for (int i = 0; i < n - 1; ++i) {
        if (dt[i] <= 1e-6 || std::abs(delta[i]) <= 1e-9) {
            m[i] = 0.0;
            m[i + 1] = 0.0;
            continue;
        }
        double a = m[i] / delta[i];
        double b = m[i + 1] / delta[i];
        double r2 = a * a + b * b;
        if (r2 > 9.0) {
            double tau = 3.0 / std::sqrt(r2);
            m[i] = tau * a * delta[i];
            m[i + 1] = tau * b * delta[i];
        }
    }

    QVector<DataCubicSegment> segments;
    segments.reserve(n - 1);
    for (int i = 0; i < n - 1; ++i) {
        double thirdDt = dt[i] / 3.0;
        double c1s = qBound(0.0, pts[i].s + m[i] * thirdDt, static_cast<double>(maxSpeed));
        double c2s = qBound(0.0, pts[i + 1].s - m[i + 1] * thirdDt, static_cast<double>(maxSpeed));
        segments.push_back({pts[i].t, pts[i].s, c1s, c2s, pts[i + 1].t, pts[i + 1].s});
    }
    return segments;
}

}

FanCurveWidget::FanCurveWidget(QWidget *parent)
    : QWidget(parent)
{
    m_speeds.resize(kPoints);
    m_temps.resize(kPoints);
    for (int i = 0; i < kPoints; ++i) {
        m_temps[i] = kTempMin + i * (kTempMax - kTempMin) / (kPoints - 1);
        m_speeds[i] = 0;
    }
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void FanCurveWidget::setPoints(const QVector<int> &speeds, const QVector<int> &temps)
{
    if (speeds.size() != kPoints || temps.size() != kPoints - 1)
        return;
    for (int i = 0; i < kPoints; ++i)
        m_speeds[i] = qBound(kSpeedMin, speeds[i], kSpeedMax);
    m_temps.resize(kPoints);
    m_temps[0] = 0;
    int prevT = 0;
    for (int i = 0; i < kPoints - 1; ++i) {
        int t = qBound(prevT + 1, temps[i], kTempMax);
        m_temps[i + 1] = t;
        prevT = t;
    }
    update();
}

QVector<int> FanCurveWidget::getSpeeds() const { return m_speeds; }

QVector<int> FanCurveWidget::getTemps() const
{
    QVector<int> out;
    for (int i = 1; i < kPoints; ++i)
        out.push_back(m_temps[i]);
    return out;
}

void FanCurveWidget::setLiveStatus(int tempC, int targetSpeed, int actualRpm)
{
    if (m_liveTemp == tempC && m_liveSpeed == targetSpeed && m_liveRpm == actualRpm)
        return;
    m_liveTemp = tempC;
    m_liveSpeed = targetSpeed;
    m_liveRpm = actualRpm;
    update();
}

void FanCurveWidget::clearLiveStatus()
{
    if (m_liveTemp == -1 && m_liveSpeed == -1 && m_liveRpm == -1)
        return;
    m_liveTemp = -1;
    m_liveSpeed = -1;
    m_liveRpm = -1;
    update();
}

int FanCurveWidget::evaluateCurve(const QVector<int> &speeds, const QVector<int> &temps, double tempC)
{
    const QVector<DataCubicSegment> segments = buildDataSplineSegments(speeds, temps, kTempMax, kSpeedMax);
    if (segments.isEmpty())
        return 0;

    double clampedT = qBound(static_cast<double>(kTempMin), tempC, static_cast<double>(kTempMax));
    for (const auto &seg : segments) {
        if (clampedT <= seg.t1 || &seg == &segments.last()) {
            double dt = seg.t1 - seg.t0;
            if (dt <= 1e-6)
                return qBound(kSpeedMin, static_cast<int>(std::round(seg.s0)), kSpeedMax);
            double u = qBound(0.0, (clampedT - seg.t0) / dt, 1.0);
            double inv = 1.0 - u;
            double y = inv * inv * inv * seg.s0
                     + 3.0 * inv * inv * u * seg.c1s
                     + 3.0 * inv * u * u * seg.c2s
                     + u * u * u * seg.s1;
            return qBound(kSpeedMin, static_cast<int>(std::round(y)), kSpeedMax);
        }
    }
    return qBound(kSpeedMin, static_cast<int>(std::round(segments.last().s1)), kSpeedMax);
}

QSize FanCurveWidget::minimumSizeHint() const { return {320, 220}; }
QSize FanCurveWidget::sizeHint() const { return {480, 260}; }

QRectF FanCurveWidget::chartRect() const
{
    double w = std::max(80.0, static_cast<double>(width() - kPadLeft - kPadRight));
    double h = std::max(80.0, static_cast<double>(height() - kPadTop - kPadBottom));
    return QRectF(kPadLeft, kPadTop, w, h);
}

QRectF FanCurveWidget::cellRect(int index) const
{
    QRectF r = chartRect();
    double cellW = r.width() / kPoints;
    return QRectF(r.left() + index * cellW + 1.0, r.bottom() + 22.0, cellW - 2.0, 30.0);
}

QPointF FanCurveWidget::toCanvas(double temp, double speed) const
{
    QRectF r = chartRect();
    double clampedT = qBound(static_cast<double>(kTempMin), temp, static_cast<double>(kTempMax));
    double clampedS = qBound(static_cast<double>(kSpeedMin), speed, static_cast<double>(kSpeedMax));
    double x = r.left() + (clampedT - kTempMin) / (kTempMax - kTempMin) * r.width();
    double y = r.bottom() - (clampedS - kSpeedMin) / (kSpeedMax - kSpeedMin) * r.height();
    return {x, y};
}

QPoint FanCurveWidget::fromCanvas(QPointF p) const
{
    QRectF r = chartRect();
    int temp = qBound(kTempMin, static_cast<int>(std::round((p.x() - r.left()) / r.width() * (kTempMax - kTempMin) + kTempMin)), kTempMax);
    int speed = qBound(kSpeedMin, static_cast<int>(std::round((r.bottom() - p.y()) / r.height() * (kSpeedMax - kSpeedMin) + kSpeedMin)), kSpeedMax);
    return {temp, speed};
}

int FanCurveWidget::hitTestDot(QPointF pos) const
{
    int bestIdx = -1;
    double bestDist = kDotR + 6.0;
    for (int i = 0; i < kPoints; ++i) {
        double dist = QLineF(pos, toCanvas(m_temps[i], m_speeds[i])).length();
        if (dist <= bestDist) {
            bestDist = dist;
            bestIdx = i;
        }
    }
    return bestIdx;
}

int FanCurveWidget::hitTestCell(QPointF pos) const
{
    for (int i = 0; i < kPoints; ++i) {
        if (cellRect(i).contains(pos))
            return i;
    }
    return -1;
}

int FanCurveWidget::activePointIndex() const
{
    if (m_dragging >= 0) return m_dragging;
    if (m_hovered >= 0) return m_hovered;
    return m_selected;
}

void FanCurveWidget::setPointTempClamped(int index, int newTemp)
{
    if (index <= 0 || index >= kPoints)
        return;
    int minT = (index > 1) ? m_temps[index - 1] + 1 : 1;
    int maxT = (index < kPoints - 1) ? m_temps[index + 1] - 1 : kTempMax;
    minT = qBound(1, minT, kTempMax);
    maxT = qBound(1, maxT, kTempMax);
    if (minT <= maxT)
        m_temps[index] = qBound(minT, newTemp, maxT);
}

QVector<FanCurveWidget::CubicSegment> FanCurveWidget::buildCurveSegments() const
{
    const QVector<DataCubicSegment> dataSegments = buildDataSplineSegments(m_speeds, getTemps(), kTempMax, kSpeedMax);
    QVector<CubicSegment> segments;
    segments.reserve(dataSegments.size());
    for (const auto &seg : dataSegments) {
        double thirdDt = (seg.t1 - seg.t0) / 3.0;
        segments.push_back({
            toCanvas(seg.t0, seg.s0),
            toCanvas(seg.t0 + thirdDt, seg.c1s),
            toCanvas(seg.t1 - thirdDt, seg.c2s),
            toCanvas(seg.t1, seg.s1)
        });
    }
    return segments;
}

QPointF FanCurveWidget::evaluateCurveAtX(double canvasX, const QVector<CubicSegment> &segments) const
{
    if (segments.isEmpty())
        return toCanvas(0, 0);

    double x = qBound(segments.first().p0.x(), canvasX, segments.last().p1.x());
    for (const auto &seg : segments) {
        if (x <= seg.p1.x() || &seg == &segments.last()) {
            double dx = seg.p1.x() - seg.p0.x();
            if (dx <= 1e-6)
                return seg.p0;
            double t = qBound(0.0, (x - seg.p0.x()) / dx, 1.0);
            double u = 1.0 - t;
            double y = u * u * u * seg.p0.y()
                     + 3.0 * u * u * t * seg.c1.y()
                     + 3.0 * u * t * t * seg.c2.y()
                     + t * t * t * seg.p1.y();
            return {x, y};
        }
    }
    return segments.last().p1;
}

void FanCurveWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    const bool enabled = isEnabled();
    const QPalette pal = palette();
    const QPalette::ColorGroup cg = enabled ? QPalette::Active : QPalette::Disabled;

    QColor bg = pal.color(cg, QPalette::Base);
    QColor winBg = pal.color(QPalette::Window);
    QColor border = pal.color(cg, QPalette::Mid);
    QColor text = pal.color(cg, QPalette::Text);
    QColor mutedText = text;
    mutedText.setAlpha(enabled ? 165 : 110);
    QColor line = enabled ? pal.color(QPalette::Highlight) : border;
    QColor gridMajor = border;
    gridMajor.setAlpha(enabled ? 95 : 55);
    QColor gridMinor = border;
    gridMinor.setAlpha(enabled ? 40 : 25);

    QRectF r = chartRect();
    p.fillRect(rect(), winBg);
    p.fillRect(r, bg);

    QFont baseFont = p.font();
    QFont smallFont = baseFont;
    smallFont.setPointSizeF(std::max(7.5, baseFont.pointSizeF() * 0.85));
    QFont boldSmallFont = smallFont;
    boldSmallFont.setBold(true);

    p.setFont(smallFont);

    for (int t = 0; t <= kTempMax; t += 10) {
        QPointF pt = toCanvas(t, 0);
        bool major = (t % 20 == 0);
        p.setPen(QPen(major ? gridMajor : gridMinor, 1, major ? Qt::DotLine : Qt::SolidLine));
        p.drawLine(QPointF(pt.x(), r.top()), QPointF(pt.x(), r.bottom()));
        if (major) {
            p.setPen(mutedText);
            p.drawText(QRectF(pt.x() - 18, r.bottom() + 3, 36, 15),
                       Qt::AlignCenter, QString("%1°").arg(t));
        }
    }

    for (int s = 0; s <= kSpeedMax; s += 25) {
        QPointF ps = toCanvas(0, s);
        bool isHundred = (s == 100);
        QColor gCol = isHundred ? border : gridMajor;
        if (isHundred)
            gCol.setAlpha(enabled ? 150 : 80);
        p.setPen(QPen(gCol, 1, isHundred ? Qt::DashLine : Qt::DotLine));
        p.drawLine(QPointF(r.left(), ps.y()), QPointF(r.right(), ps.y()));
        p.setPen(mutedText);
        p.drawText(QRectF(2, ps.y() - 8, kPadLeft - 7, 16),
                   Qt::AlignRight | Qt::AlignVCenter, QString("%1%").arg(s));
    }

    p.setPen(QPen(border, 1));
    p.setBrush(Qt::NoBrush);
    p.drawRect(r);

    const QVector<CubicSegment> segments = buildCurveSegments();
    QPainterPath path;
    if (!segments.isEmpty()) {
        path.moveTo(segments.first().p0);
        for (const auto &seg : segments) {
            if (seg.p1.x() - seg.p0.x() <= 1e-6)
                path.lineTo(seg.p1);
            else
                path.cubicTo(seg.c1, seg.c2, seg.p1);
        }
    }

    QPainterPath fillPath = path;
    fillPath.lineTo(toCanvas(kTempMax, kSpeedMin));
    fillPath.lineTo(toCanvas(kTempMin, kSpeedMin));
    fillPath.closeSubpath();

    QLinearGradient fillGrad(0, r.top(), 0, r.bottom());
    QColor fillTop = line;
    fillTop.setAlpha(enabled ? 65 : 25);
    QColor fillBot = line;
    fillBot.setAlpha(enabled ? 8 : 4);
    fillGrad.setColorAt(0.0, fillTop);
    fillGrad.setColorAt(1.0, fillBot);
    p.fillPath(fillPath, fillGrad);

    p.setPen(QPen(line, 2.2));
    p.drawPath(path);

    const int activeIdx = enabled ? activePointIndex() : -1;
    const bool showCurveSample = enabled && m_dragging < 0 && m_hovered < 0 && m_cursorInChart;
    const bool hasLive = (m_liveTemp >= 0);

    if (hasLive) {
        int clampedLiveTemp = qBound(kTempMin, m_liveTemp, kTempMax);
        int displayLiveSpeed = (m_liveSpeed >= 0) ? qBound(kSpeedMin, m_liveSpeed, kSpeedMax)
                                                  : evaluateCurve(m_speeds, getTemps(), clampedLiveTemp);
        QPointF livePt = toCanvas(clampedLiveTemp, displayLiveSpeed);
        QColor liveCol = enabled ? QColor(46, 204, 113) : mutedText;
        QColor liveGuide = liveCol;
        liveGuide.setAlpha(enabled ? 110 : 55);
        p.setPen(QPen(liveGuide, 1.2, Qt::DashLine));
        p.drawLine(QPointF(livePt.x(), r.top()), QPointF(livePt.x(), r.bottom()));

        QColor liveHalo = liveCol;
        liveHalo.setAlpha(enabled ? 65 : 30);
        p.setBrush(liveHalo);
        p.setPen(Qt::NoPen);
        p.drawEllipse(livePt, kDotR + 4.5, kDotR + 4.5);

        p.setBrush(liveCol);
        p.setPen(QPen(bg, 1.8));
        p.drawEllipse(livePt, 4.5, 4.5);
    }

    if (activeIdx >= 0) {
        QPointF ac = toCanvas(m_temps[activeIdx], m_speeds[activeIdx]);
        QColor guideCol = line;
        guideCol.setAlpha(130);
        p.setPen(QPen(guideCol, 1, Qt::DashLine));
        p.drawLine(QPointF(ac.x(), r.top()), QPointF(ac.x(), r.bottom()));
        p.drawLine(QPointF(r.left(), ac.y()), QPointF(r.right(), ac.y()));
    } else if (showCurveSample) {
        QPointF sampleCanvas = evaluateCurveAtX(m_cursorPos.x(), segments);
        QColor guideCol = line;
        guideCol.setAlpha(85);
        p.setPen(QPen(guideCol, 1, Qt::DotLine));
        p.drawLine(QPointF(sampleCanvas.x(), r.top()), QPointF(sampleCanvas.x(), r.bottom()));
        p.setBrush(line);
        p.setPen(QPen(bg, 1.5));
        p.drawEllipse(sampleCanvas, 3.5, 3.5);
    }

    for (int i = 0; i < kPoints; ++i) {
        QPointF c = toCanvas(m_temps[i], m_speeds[i]);
        bool isActive = (i == activeIdx);
        bool isFirst = (i == 0);

        if (isActive) {
            QColor halo = line;
            halo.setAlpha(70);
            p.setBrush(halo);
            p.setPen(Qt::NoPen);
            p.drawEllipse(c, kDotR + 5, kDotR + 5);
        }

        p.setBrush(isFirst ? bg : line);
        p.setPen(QPen(line, isActive ? 2.5 : 2.0));
        p.drawEllipse(c, isActive ? kDotR + 1.5 : kDotR, isActive ? kDotR + 1.5 : kDotR);
    }

    QString liveSummary;
    if (hasLive) {
        if (m_liveRpm >= 0) {
            liveSummary = (m_liveSpeed >= 0)
                ? QString("Live: %1°C • %2% • %3 RPM").arg(m_liveTemp).arg(m_liveSpeed).arg(m_liveRpm)
                : QString("Live: %1°C • %2 RPM").arg(m_liveTemp).arg(m_liveRpm);
        } else if (m_liveSpeed >= 0) {
            liveSummary = QString("Live: %1°C • %2%").arg(m_liveTemp).arg(m_liveSpeed);
        } else {
            liveSummary = QString("Live: %1°C").arg(m_liveTemp);
        }
    }

    p.setFont(boldSmallFont);
    QString headerLeft = (!liveSummary.isEmpty() && activeIdx >= 0)
        ? liveSummary
        : (enabled
            ? QString("Drag points, scroll, or use arrow keys")
            : QString("Enable advanced fan control to edit curve"));
    p.setPen(mutedText);
    p.drawText(QRectF(r.left(), 4, r.width() * 0.58, kPadTop - 6),
               Qt::AlignLeft | Qt::AlignVCenter, headerLeft);

    if (activeIdx >= 0) {
        QString pointDesc = (activeIdx == 0)
            ? QString("Base (<%1°C)  %2%").arg(m_temps[1]).arg(m_speeds[0])
            : QString("Pt %1  %2°C • %3%").arg(activeIdx + 1).arg(m_temps[activeIdx]).arg(m_speeds[activeIdx]);
        p.setPen(line);
        p.drawText(QRectF(r.left() + r.width() * 0.55, 4, r.width() * 0.45, kPadTop - 6),
                   Qt::AlignRight | Qt::AlignVCenter, pointDesc);

        QPointF ac = toCanvas(m_temps[activeIdx], m_speeds[activeIdx]);
        QString badgeText = (activeIdx == 0)
            ? QString("%1% (<%2°C)").arg(m_speeds[0]).arg(m_temps[1])
            : QString("%1% @ %2°C").arg(m_speeds[activeIdx]).arg(m_temps[activeIdx]);

        QFontMetrics fm(boldSmallFont);
        double pillW = fm.horizontalAdvance(badgeText) + 14.0;
        double pillH = 20.0;
        double px = ac.x() - pillW * 0.5;
        double py = ac.y() - pillH - 11.0;
        if (py < r.top() + 3.0)
            py = ac.y() + 11.0;
        px = qBound(r.left() + 3.0, px, r.right() - pillW - 3.0);

        QRectF pillRect(px, py, pillW, pillH);
        p.setBrush(bg);
        p.setPen(QPen(line, 1.2));
        p.drawRoundedRect(pillRect, 4, 4);
        p.setPen(text);
        p.drawText(pillRect, Qt::AlignCenter, badgeText);
    } else if (showCurveSample) {
        QPointF sampleCanvas = evaluateCurveAtX(m_cursorPos.x(), segments);
        QPoint sampleVal = fromCanvas(sampleCanvas);
        QString sampleDesc = QString("~%1°C • %2%").arg(sampleVal.x()).arg(sampleVal.y());
        p.setPen(mutedText);
        p.drawText(QRectF(r.left() + r.width() * 0.55, 4, r.width() * 0.45, kPadTop - 6),
                   Qt::AlignRight | Qt::AlignVCenter, sampleDesc);
    } else if (!liveSummary.isEmpty()) {
        p.setPen(enabled ? QColor(46, 204, 113) : mutedText);
        p.drawText(QRectF(r.left() + r.width() * 0.55, 4, r.width() * 0.45, kPadTop - 6),
                   Qt::AlignRight | Qt::AlignVCenter, liveSummary);
    }

    for (int i = 0; i < kPoints; ++i) {
        QRectF cr = cellRect(i);
        bool isActive = (i == activeIdx);

        QColor cellBg = bg;
        if (isActive && enabled) {
            cellBg = line;
            cellBg.setAlpha(32);
        }
        p.setBrush(cellBg);
        p.setPen(QPen(isActive && enabled ? line : gridMajor, isActive ? 1.2 : 0.8));
        p.drawRoundedRect(cr, 3, 3);

        QString topLabel = (i == 0)
            ? QString("<%1°").arg(m_temps[1])
            : QString("%1°C").arg(m_temps[i]);
        QString botLabel = QString("%1%").arg(m_speeds[i]);

        p.setFont(smallFont);
        p.setPen(mutedText);
        p.drawText(QRectF(cr.left(), cr.top() + 1, cr.width(), cr.height() * 0.46),
                   Qt::AlignCenter, topLabel);

        p.setFont(boldSmallFont);
        p.setPen(isActive && enabled ? line : text);
        p.drawText(QRectF(cr.left(), cr.top() + cr.height() * 0.46, cr.width(), cr.height() * 0.50),
                   Qt::AlignCenter, botLabel);
    }
}

void FanCurveWidget::mousePressEvent(QMouseEvent *event)
{
    if (!isEnabled() || event->button() != Qt::LeftButton)
        return;
    setFocus();
    QPointF pos = event->position();
    int dotIdx = hitTestDot(pos);
    if (dotIdx >= 0) {
        m_dragging = dotIdx;
        m_selected = dotIdx;
        setCursor(Qt::ClosedHandCursor);
        update();
        return;
    }
    int cellIdx = hitTestCell(pos);
    if (cellIdx >= 0) {
        m_selected = cellIdx;
        update();
        return;
    }
    if (m_selected >= 0) {
        m_selected = -1;
        update();
    }
}

void FanCurveWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (!isEnabled())
        return;
    QPointF pos = event->position();
    m_cursorPos = pos;
    const bool inChart = chartRect().contains(pos);

    if (m_dragging >= 0) {
        QPoint mapped = fromCanvas(pos);
        if (m_dragging > 0)
            setPointTempClamped(m_dragging, mapped.x());
        m_speeds[m_dragging] = mapped.y();
        update();
        emit curveChanged();
        return;
    }

    int dotIdx = hitTestDot(pos);
    int hoverIdx = (dotIdx >= 0) ? dotIdx : hitTestCell(pos);
    if (dotIdx >= 0) {
        setCursor(Qt::OpenHandCursor);
    } else if (hoverIdx >= 0) {
        setCursor(Qt::PointingHandCursor);
    } else {
        setCursor(Qt::ArrowCursor);
    }

    if (m_hovered != hoverIdx || m_cursorInChart != inChart || (inChart && hoverIdx < 0)) {
        m_hovered = hoverIdx;
        m_cursorInChart = inChart;
        update();
    }
}

void FanCurveWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && m_dragging >= 0) {
        int dotIdx = hitTestDot(event->position());
        m_dragging = -1;
        setCursor(dotIdx >= 0 ? Qt::OpenHandCursor : Qt::ArrowCursor);
        update();
    }
}

void FanCurveWidget::leaveEvent(QEvent *)
{
    if (m_hovered != -1 || m_cursorInChart) {
        m_hovered = -1;
        m_cursorInChart = false;
        if (m_dragging < 0)
            setCursor(Qt::ArrowCursor);
        update();
    }
}

void FanCurveWidget::wheelEvent(QWheelEvent *event)
{
    if (!isEnabled()) {
        event->ignore();
        return;
    }
    int idx = (m_hovered >= 0) ? m_hovered : m_selected;
    if (idx < 0 || idx >= kPoints) {
        event->ignore();
        return;
    }
    int delta = event->angleDelta().y();
    if (delta == 0) {
        event->ignore();
        return;
    }
    int step = (event->modifiers() & Qt::ShiftModifier) ? 5 : 1;
    int nextSpeed = qBound(kSpeedMin, m_speeds[idx] + (delta > 0 ? step : -step), kSpeedMax);
    if (nextSpeed != m_speeds[idx]) {
        m_speeds[idx] = nextSpeed;
        m_selected = idx;
        update();
        emit curveChanged();
    }
    event->accept();
}

void FanCurveWidget::keyPressEvent(QKeyEvent *event)
{
    if (!isEnabled() || m_selected < 0 || m_selected >= kPoints) {
        QWidget::keyPressEvent(event);
        return;
    }
    int step = (event->modifiers() & Qt::ShiftModifier) ? 5 : 1;
    bool changed = false;

    switch (event->key()) {
    case Qt::Key_Up: {
        int nextSpeed = qBound(kSpeedMin, m_speeds[m_selected] + step, kSpeedMax);
        if (nextSpeed != m_speeds[m_selected]) {
            m_speeds[m_selected] = nextSpeed;
            changed = true;
        }
        break;
    }
    case Qt::Key_Down: {
        int nextSpeed = qBound(kSpeedMin, m_speeds[m_selected] - step, kSpeedMax);
        if (nextSpeed != m_speeds[m_selected]) {
            m_speeds[m_selected] = nextSpeed;
            changed = true;
        }
        break;
    }
    case Qt::Key_Right: {
        if (m_selected > 0) {
            int prev = m_temps[m_selected];
            setPointTempClamped(m_selected, m_temps[m_selected] + step);
            changed = (m_temps[m_selected] != prev);
        }
        break;
    }
    case Qt::Key_Left: {
        if (m_selected > 0) {
            int prev = m_temps[m_selected];
            setPointTempClamped(m_selected, m_temps[m_selected] - step);
            changed = (m_temps[m_selected] != prev);
        }
        break;
    }
    case Qt::Key_Tab:
        m_selected = (m_selected + 1) % kPoints;
        update();
        event->accept();
        return;
    case Qt::Key_Backtab:
        m_selected = (m_selected + kPoints - 1) % kPoints;
        update();
        event->accept();
        return;
    default:
        QWidget::keyPressEvent(event);
        return;
    }

    if (changed) {
        update();
        emit curveChanged();
    }
    event->accept();
}
