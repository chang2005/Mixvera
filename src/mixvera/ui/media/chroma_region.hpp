#pragma once

#include "mixvera/core/domain_types.hpp"

#include <QImage>
#include <QPointF>
#include <QRectF>
#include <QSize>
#include <QString>
#include <QVector>

namespace mixvera::ui {

/// Where a chroma key applies. The whole frame is the default; a rectangle or
/// a polygon limits the key to that area, which is how a fixed camera keys a
/// corner screen without touching the rest of the picture.
enum class ChromaRegionMode {
    Full,
    Rect,
    Polygon,
};

struct ChromaRegion {
    ChromaRegionMode mode = ChromaRegionMode::Full;
    /// Normalised to the frame: 0..1 across width and height.
    QRectF rect = QRectF(0.0, 0.0, 1.0, 1.0);
    QVector<QPointF> points;

    bool isActive() const { return mode != ChromaRegionMode::Full; }
};

/// Reads `chromaRegionMode`, `chromaRegionRect` ("x,y,w,h") and
/// `chromaRegionPoints` ("x,y;x,y;…") from an input descriptor. Missing or
/// malformed values fall back to the full frame, never to an empty region that
/// would silently key nothing.
ChromaRegion chromaRegion(const core::InputDescriptor& input);

/// Parses a normalised "x,y;x,y;…" point list on its own, for the editor that
/// collects it from a text field. Returns an empty list for fewer than three
/// usable points.
QVector<QPointF> chromaRegionPointsFromString(const QString& value);

/// Serialises a region back into the three descriptor parameters.
void writeChromaRegion(const ChromaRegion& region,
    std::map<std::string, std::string>& params);

/// Stable key for caching a rasterised mask.
QString chromaRegionSignature(const ChromaRegion& region, QSize size);

/// A 1-bit mask where a set bit means "key this pixel". Rasterising a polygon
/// on every frame would cost more than the key itself, so the mask is built
/// when the region or the frame size changes and looked up afterwards.
///
/// UI thread only: it caches the last few masks in a shared map.
class ChromaRegionMask {
public:
    /// Returns an empty image for a full-frame region.
    QImage maskFor(const ChromaRegion& region, QSize size) const;

    /// Drops every cached mask. Tests use it to measure rebuild counts.
    static void clearCache();
    static qint64 rasterisationCount();

private:
    mutable QString signature_;
    mutable QImage mask_;
};

} // namespace mixvera::ui
