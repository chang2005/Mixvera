#include "mixvera/ui/alert_overlay.hpp"

#include <QDateTime>
#include <QFont>
#include <QFontMetrics>
#include <QPainter>

#include <algorithm>

namespace mixvera::ui {

void AlertOverlay::show(const QString& text, int durationMs, const QColor& colour, int layer)
{
    text_ = text.trimmed();
    if (text_.isEmpty()) {
        return;
    }
    colour_ = colour.isValid() ? colour : QColor("#ffcc33");
    layer_ = std::clamp(layer, 1, 4);
    startMs_ = QDateTime::currentMSecsSinceEpoch();
    endMs_ = startMs_ + std::max(500, durationMs);
}

void AlertOverlay::clear()
{
    text_.clear();
    endMs_ = 0;
}

bool AlertOverlay::active() const
{
    return !text_.isEmpty() && QDateTime::currentMSecsSinceEpoch() < endMs_;
}

QImage AlertOverlay::compose(const QImage& frame)
{
    if (frame.isNull() || !active()) {
        return frame;
    }
    QImage result = frame.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qreal remaining = static_cast<qreal>(endMs_ - now)
        / static_cast<qreal>(std::max<qint64>(1, endMs_ - startMs_));
    const qreal opacity = std::clamp(remaining * 3.0, 0.0, 1.0);

    const int bannerHeight = std::max(48, result.height() / 10);
    // Layer 1 sits at the top, layer 4 at the bottom, with even steps between.
    const int top = (result.height() - bannerHeight) * (layer_ - 1) / 3;
    const QRect banner(0, top, result.width(), bannerHeight);
    QPainter painter(&result);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setOpacity(opacity);
    painter.fillRect(banner, QColor(10, 12, 16, 225));
    painter.fillRect(QRect(banner.left(), banner.top(), banner.width(), 4), colour_);

    QFont font = painter.font();
    font.setPixelSize(std::max(16, bannerHeight / 2));
    font.setBold(true);
    painter.setFont(font);
    painter.setPen(colour_);
    painter.drawText(banner.adjusted(24, 0, -24, 0), Qt::AlignVCenter | Qt::AlignLeft, text_);
    return result;
}

} // namespace mixvera::ui
