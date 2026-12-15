#include "mixvera/ui/media/telestrator.hpp"

#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>

#include <algorithm>
#include <cmath>

namespace mixvera::ui {

namespace {

/// Arrow heads scale with the stroke so a thin pen does not get a tiny head.
qreal arrowHeadSize(int width)
{
    return std::max<qreal>(8.0, width * 3.5);
}

QPointF clampPoint(const QPointF& point)
{
    return QPointF(std::clamp(point.x(), 0.0, 1.0), std::clamp(point.y(), 0.0, 1.0));
}

} // namespace

void Telestrator::setWidth(int width)
{
    width_ = std::clamp(width, 1, 40);
}

void Telestrator::setFade(int fadeAfterMs, int fadeMs)
{
    fadeAfterMs_ = std::max(0, fadeAfterMs);
    fadeMs_ = std::max(0, fadeMs);
}

void Telestrator::beginStroke(const QPointF& point, qint64 nowMs)
{
    TelestratorStroke stroke;
    stroke.tool = tool_;
    stroke.colour = colour_;
    stroke.width = width_;
    stroke.createdAtMs = nowMs;
    stroke.points.append(clampPoint(point));
    strokes_.push_back(stroke);
    drawing_ = true;
}

void Telestrator::extendStroke(const QPointF& point)
{
    if (!drawing_) {
        return;
    }
    TelestratorStroke* stroke = last();
    if (!stroke) {
        return;
    }
    const QPointF next = clampPoint(point);
    // A free line needs every sample; the geometric tools only need the ends,
    // so the start point is kept and the end follows the pointer.
    if (stroke->tool == TelestratorTool::Freehand) {
        if (!stroke->points.isEmpty()) {
            const QPointF delta = next - stroke->points.back();
            if (std::abs(delta.x()) < 0.0005 && std::abs(delta.y()) < 0.0005) {
                return;
            }
        }
        stroke->points.append(next);
        return;
    }
    if (stroke->points.size() < 2) {
        stroke->points.append(next);
    } else {
        stroke->points.last() = next;
    }
}

void Telestrator::endStroke(qint64 nowMs)
{
    if (!drawing_) {
        return;
    }
    drawing_ = false;
    TelestratorStroke* stroke = last();
    if (!stroke) {
        return;
    }
    if (stroke->points.isEmpty()) {
        strokes_.pop_back();
        return;
    }
    // A click that never moved leaves a zero-length shape, which paints as
    // nothing but would still hold a fading slot.
    if (stroke->tool != TelestratorTool::Freehand) {
        const QPointF start = stroke->points.first();
        const QPointF end = stroke->points.last();
        const qreal span = std::max(std::abs(end.x() - start.x()),
            std::abs(end.y() - start.y()));
        if (span < 0.002) {
            strokes_.pop_back();
            return;
        }
    } else if (stroke->points.size() < 2) {
        strokes_.pop_back();
        return;
    }
    stroke->createdAtMs = nowMs;
}

void Telestrator::addText(const QPointF& point, const QString& text, qint64 nowMs)
{
    if (text.isEmpty()) {
        return;
    }
    TelestratorStroke stroke;
    stroke.tool = TelestratorTool::Text;
    stroke.colour = colour_;
    stroke.width = width_;
    stroke.text = text;
    stroke.createdAtMs = nowMs;
    stroke.points.append(clampPoint(point));
    strokes_.push_back(stroke);
}

float Telestrator::opacityOf(const TelestratorStroke& stroke, qint64 nowMs) const
{
    if (fadeAfterMs_ <= 0 || fadeMs_ <= 0) {
        return 1.0F;
    }
    const qint64 age = nowMs - stroke.createdAtMs;
    if (age <= fadeAfterMs_) {
        return 1.0F;
    }
    const qint64 into = age - fadeAfterMs_;
    if (into >= fadeMs_) {
        return 0.0F;
    }
    return 1.0F - static_cast<float>(into) / static_cast<float>(fadeMs_);
}

void Telestrator::tick(qint64 nowMs)
{
    if (fadeAfterMs_ <= 0 || fadeMs_ <= 0) {
        return;
    }
    const qint64 life = static_cast<qint64>(fadeAfterMs_) + fadeMs_;
    strokes_.erase(std::remove_if(strokes_.begin(), strokes_.end(),
                       [&](const TelestratorStroke& stroke) {
                           return nowMs - stroke.createdAtMs >= life;
                       }),
        strokes_.end());
}

void Telestrator::clear()
{
    strokes_.clear();
    drawing_ = false;
}

TelestratorStroke* Telestrator::last()
{
    return strokes_.empty() ? nullptr : &strokes_.back();
}

void Telestrator::paintStroke(QPainter& painter, const TelestratorStroke& stroke,
    const QRectF& bounds, float opacity)
{
    if (stroke.points.isEmpty() || opacity <= 0.0F) {
        return;
    }
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    QColor colour = stroke.colour;
    colour.setAlphaF(std::clamp(static_cast<float>(colour.alphaF()) * opacity, 0.0F, 1.0F));

    auto map = [&](const QPointF& point) {
        return QPointF(bounds.left() + point.x() * bounds.width(),
            bounds.top() + point.y() * bounds.height());
    };

    if (stroke.tool == TelestratorTool::Text) {
        // Text scales with the frame so a 1080p programme and a 480p preview
        // show the same layout.
        const qreal size = std::max<qreal>(10.0, bounds.height() * 0.05);
        QFont font(QStringLiteral("Segoe UI"), -1, QFont::DemiBold);
        font.setPixelSize(static_cast<int>(std::lround(size)));
        painter.setFont(font);
        const QPointF origin = map(stroke.points.first());
        // A dark outline keeps the label readable over any picture.
        painter.setPen(QPen(QColor(0, 0, 0, static_cast<int>(140 * opacity)), 3.0));
        painter.drawText(origin, stroke.text);
        painter.setPen(colour);
        painter.drawText(origin, stroke.text);
        painter.restore();
        return;
    }

    QPen pen(colour, std::max<qreal>(1.0, stroke.width * bounds.width() / 1920.0),
        Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);

    switch (stroke.tool) {
    case TelestratorTool::Freehand: {
        QPainterPath path;
        path.moveTo(map(stroke.points.first()));
        for (int index = 1; index < stroke.points.size(); ++index) {
            path.lineTo(map(stroke.points[index]));
        }
        painter.drawPath(path);
        break;
    }
    case TelestratorTool::Line:
        if (stroke.points.size() >= 2) {
            painter.drawLine(map(stroke.points.first()), map(stroke.points.last()));
        }
        break;
    case TelestratorTool::Arrow: {
        if (stroke.points.size() < 2) {
            break;
        }
        const QPointF start = map(stroke.points.first());
        const QPointF end = map(stroke.points.last());
        painter.drawLine(start, end);
        const qreal angle = std::atan2(end.y() - start.y(), end.x() - start.x());
        const qreal head = arrowHeadSize(stroke.width);
        const qreal spread = 0.45;
        QPolygonF headShape;
        headShape << end
                  << end + QPointF(-std::cos(angle - spread) * head,
                         -std::sin(angle - spread) * head)
                  << end + QPointF(-std::cos(angle + spread) * head,
                         -std::sin(angle + spread) * head);
        painter.setBrush(colour);
        painter.drawPolygon(headShape);
        break;
    }
    case TelestratorTool::Rectangle:
        if (stroke.points.size() >= 2) {
            painter.drawRect(QRectF(map(stroke.points.first()), map(stroke.points.last()))
                                 .normalized());
        }
        break;
    case TelestratorTool::Ellipse:
        if (stroke.points.size() >= 2) {
            painter.drawEllipse(QRectF(map(stroke.points.first()), map(stroke.points.last()))
                                    .normalized());
        }
        break;
    case TelestratorTool::Text:
        break;
    }
    painter.restore();
}

bool Telestrator::mapToFrame(const QPointF& widgetPoint, const QRectF& pictureRect,
    QPointF* normalised)
{
    if (normalised == nullptr || pictureRect.width() <= 0 || pictureRect.height() <= 0) {
        return false;
    }
    if (!pictureRect.contains(widgetPoint)) {
        return false;
    }
    *normalised = QPointF((widgetPoint.x() - pictureRect.left()) / pictureRect.width(),
        (widgetPoint.y() - pictureRect.top()) / pictureRect.height());
    return true;
}

QImage Telestrator::compose(const QImage& frame, qint64 nowMs) const
{
    if (frame.isNull() || strokes_.empty()) {
        return frame;
    }
    bool visible = false;
    for (const auto& stroke : strokes_) {
        if (opacityOf(stroke, nowMs) > 0.0F) {
            visible = true;
            break;
        }
    }
    if (!visible) {
        return frame;
    }
    QImage result = frame.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&result);
    const QRectF bounds(0, 0, result.width(), result.height());
    for (const auto& stroke : strokes_) {
        paintStroke(painter, stroke, bounds, opacityOf(stroke, nowMs));
    }
    painter.end();
    return result;
}

} // namespace mixvera::ui
