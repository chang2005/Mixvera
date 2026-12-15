#include "mixvera/ui/media/chroma_region.hpp"

#include <QHash>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QStringList>

#include <algorithm>
#include <cmath>

namespace mixvera::ui {

namespace {

qint64 gRasterisations = 0;

/// Rasterising a polygon per frame costs more than the key itself, and a show
/// keeps one region per camera, so masks are cached process-wide by
/// (region, frame size) and capped so dragging a point cannot grow the map
/// without bound.
constexpr int kMaxCachedMasks = 12;
QHash<QString, QImage>& maskCache()
{
    static QHash<QString, QImage> cache;
    return cache;
}
QStringList& maskCacheOrder()
{
    static QStringList order;
    return order;
}

QString param(const core::InputDescriptor& input, const char* key)
{
    const auto it = input.params.find(key);
    return it == input.params.end() ? QString() : QString::fromStdString(it->second);
}

QRectF parseRect(const QString& value)
{
    const QStringList parts = value.split(QLatin1Char(','), Qt::KeepEmptyParts);
    if (parts.size() < 4) {
        return {};
    }
    bool ok[4] = { false, false, false, false };
    qreal numbers[4] = { 0.0, 0.0, 0.0, 0.0 };
    for (int index = 0; index < 4; ++index) {
        numbers[index] = parts.at(index).trimmed().toDouble(&ok[index]);
        if (!ok[index]) {
            return {};
        }
    }
    QRectF rect(numbers[0], numbers[1], numbers[2], numbers[3]);
    // Normalised input; clamp so a stale project cannot key outside the frame.
    rect.setLeft(std::clamp(rect.left(), 0.0, 1.0));
    rect.setTop(std::clamp(rect.top(), 0.0, 1.0));
    rect.setRight(std::clamp(rect.right(), 0.0, 1.0));
    rect.setBottom(std::clamp(rect.bottom(), 0.0, 1.0));
    if (rect.width() <= 0.0 || rect.height() <= 0.0) {
        return {};
    }
    return rect;
}

QVector<QPointF> parsePoints(const QString& value)
{
    QVector<QPointF> points;
    const QStringList pairs = value.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (const QString& pair : pairs) {
        const QStringList parts = pair.split(QLatin1Char(','), Qt::KeepEmptyParts);
        if (parts.size() < 2) {
            continue;
        }
        bool xOk = false;
        bool yOk = false;
        const qreal x = parts.at(0).trimmed().toDouble(&xOk);
        const qreal y = parts.at(1).trimmed().toDouble(&yOk);
        if (!xOk || !yOk) {
            continue;
        }
        points.append(QPointF(std::clamp(x, 0.0, 1.0), std::clamp(y, 0.0, 1.0)));
    }
    // Fewer than three points cannot enclose an area.
    if (points.size() < 3) {
        points.clear();
    }
    return points;
}

} // namespace

QVector<QPointF> chromaRegionPointsFromString(const QString& value) { return parsePoints(value); }

ChromaRegion chromaRegion(const core::InputDescriptor& input)
{
    ChromaRegion region;
    const QString mode = param(input, "chromaRegionMode").trimmed().toLower();
    if (mode == QLatin1String("rect")) {
        region.mode = ChromaRegionMode::Rect;
    } else if (mode == QLatin1String("polygon")) {
        region.mode = ChromaRegionMode::Polygon;
    }
    const QRectF rect = parseRect(param(input, "chromaRegionRect"));
    if (rect.isValid() && !rect.isEmpty()) {
        region.rect = rect;
    }
    region.points = parsePoints(param(input, "chromaRegionPoints"));
    // A polygon mode with an unusable point list must not become "key
    // nothing": fall back to the rectangle, then to the full frame.
    if (region.mode == ChromaRegionMode::Polygon && region.points.isEmpty()) {
        region.mode = ChromaRegionMode::Rect;
    }
    if (region.mode == ChromaRegionMode::Rect
        && (region.rect.width() >= 0.999 && region.rect.height() >= 0.999)) {
        region.mode = ChromaRegionMode::Full;
    }
    return region;
}

void writeChromaRegion(const ChromaRegion& region,
    std::map<std::string, std::string>& params)
{
    switch (region.mode) {
    case ChromaRegionMode::Full:
        params["chromaRegionMode"] = "full";
        break;
    case ChromaRegionMode::Rect:
        params["chromaRegionMode"] = "rect";
        break;
    case ChromaRegionMode::Polygon:
        params["chromaRegionMode"] = "polygon";
        break;
    }
    params["chromaRegionRect"] = QStringLiteral("%1,%2,%3,%4")
                                     .arg(region.rect.x(), 0, 'g', 6)
                                     .arg(region.rect.y(), 0, 'g', 6)
                                     .arg(region.rect.width(), 0, 'g', 6)
                                     .arg(region.rect.height(), 0, 'g', 6)
                                     .toStdString();
    QStringList pairs;
    for (const QPointF& point : region.points) {
        pairs << QStringLiteral("%1,%2")
                     .arg(point.x(), 0, 'g', 6)
                     .arg(point.y(), 0, 'g', 6);
    }
    params["chromaRegionPoints"] = pairs.join(QLatin1Char(';')).toStdString();
}

QString chromaRegionSignature(const ChromaRegion& region, QSize size)
{
    QString signature = QStringLiteral("%1:%2x%3:").arg(static_cast<int>(region.mode))
                            .arg(size.width())
                            .arg(size.height());
    if (region.mode == ChromaRegionMode::Rect) {
        signature += QStringLiteral("%1,%2,%3,%4")
                         .arg(region.rect.x(), 0, 'g', 8)
                         .arg(region.rect.y(), 0, 'g', 8)
                         .arg(region.rect.width(), 0, 'g', 8)
                         .arg(region.rect.height(), 0, 'g', 8);
    } else if (region.mode == ChromaRegionMode::Polygon) {
        for (const QPointF& point : region.points) {
            signature += QStringLiteral("%1,%2;").arg(point.x(), 0, 'g', 8).arg(point.y(), 0, 'g', 8);
        }
    }
    return signature;
}

QImage ChromaRegionMask::maskFor(const ChromaRegion& region, QSize size) const
{
    if (region.mode == ChromaRegionMode::Full || size.isEmpty()) {
        return {};
    }
    const QString signature = chromaRegionSignature(region, size);
    if (signature == signature_ && !mask_.isNull()) {
        return mask_;
    }
    auto& cache = maskCache();
    const auto cached = cache.constFind(signature);
    if (cached != cache.constEnd()) {
        signature_ = signature;
        mask_ = cached.value();
        return mask_;
    }

    // QPainter cannot paint onto Format_Mono, so the shape is rasterised into
    // an alpha buffer and then packed into bits. This runs only when the
    // region or the frame size changes.
    QImage coverage(size, QImage::Format_ARGB32_Premultiplied);
    coverage.fill(Qt::transparent);
    {
        QPainter painter(&coverage);
        painter.setRenderHint(QPainter::Antialiasing, false);
        painter.setPen(Qt::NoPen);
        painter.setBrush(Qt::white);
        if (region.mode == ChromaRegionMode::Rect) {
            const QRectF scaled(region.rect.x() * size.width(),
                region.rect.y() * size.height(), region.rect.width() * size.width(),
                region.rect.height() * size.height());
            painter.drawRect(scaled);
        } else {
            QPolygonF polygon;
            polygon.reserve(region.points.size());
            for (const QPointF& point : region.points) {
                polygon.append(QPointF(point.x() * size.width(), point.y() * size.height()));
            }
            QPainterPath path;
            path.addPolygon(polygon);
            path.closeSubpath();
            painter.drawPath(path);
        }
    }

    QImage mask(size, QImage::Format_Mono);
    mask.fill(0);
    // Format_Mono packs eight pixels per byte, most significant bit first.
    for (int y = 0; y < size.height(); ++y) {
        const auto* row = reinterpret_cast<const QRgb*>(coverage.constScanLine(y));
        auto* bits = mask.scanLine(y);
        for (int x = 0; x < size.width(); ++x) {
            if (qAlpha(row[x]) >= 128) {
                bits[x >> 3] |= static_cast<uchar>(0x80 >> (x & 7));
            }
        }
    }
    ++gRasterisations;
    signature_ = signature;
    mask_ = mask;
    cache.insert(signature, mask);
    auto& order = maskCacheOrder();
    order.append(signature);
    while (order.size() > kMaxCachedMasks) {
        cache.remove(order.takeFirst());
    }
    return mask_;
}

void ChromaRegionMask::clearCache()
{
    gRasterisations = 0;
    maskCache().clear();
    maskCacheOrder().clear();
}

qint64 ChromaRegionMask::rasterisationCount() { return gRasterisations; }

} // namespace mixvera::ui
