#pragma once

#include <QColor>
#include <QImage>
#include <QPointF>
#include <QString>
#include <QVector>

#include <vector>

namespace mixvera::ui {

/// What a stroke draws between its points.
enum class TelestratorTool {
    Freehand,
    Line,
    Arrow,
    Rectangle,
    Ellipse,
    Text,
};

/// One annotation. Points are normalised to the programme frame (0..1), so a
/// stroke stays on the same part of the picture when the canvas, the window or
/// the preview / programme assignment changes.
struct TelestratorStroke {
    TelestratorTool tool = TelestratorTool::Freehand;
    QColor colour = QColor(255, 230, 60);
    int width = 4;
    QVector<QPointF> points;
    QString text;
    /// When the stroke was finished. Strokes fade out `fadeAfterMs` later.
    qint64 createdAtMs = 0;
};

/// Freeze-frame style drawing over the programme.
///
/// The telestrator owns no widget and no timer: the stage view hands it
/// normalised points, and the main window asks it to compose onto the programme
/// frame each tick. Keeping it that way means the same strokes show on the
/// programme monitor, the fullscreen output and a snapshot without the drawing
/// code being copied into each of them.
class Telestrator {
public:
    /// Default fade: strokes stay fully visible for four seconds and then fade
    /// out over half a second. 0 disables the fade.
    static constexpr int kDefaultFadeAfterMs = 4000;
    static constexpr int kDefaultFadeMs = 500;

    void setTool(TelestratorTool tool) { tool_ = tool; }
    TelestratorTool tool() const { return tool_; }

    void setColour(const QColor& colour) { colour_ = colour; }
    QColor colour() const { return colour_; }

    void setWidth(int width);
    int width() const { return width_; }

    void setFade(int fadeAfterMs, int fadeMs);
    int fadeAfterMs() const { return fadeAfterMs_; }
    int fadeMs() const { return fadeMs_; }

    /// Starts a stroke at a normalised point.
    void beginStroke(const QPointF& point, qint64 nowMs);
    /// Adds a point to the stroke in progress.
    void extendStroke(const QPointF& point);
    /// Finishes the stroke. A stroke with one point for a shape is dropped, so
    /// a stray click does not leave a dot behind.
    void endStroke(qint64 nowMs);
    bool drawing() const { return drawing_; }

    /// Adds a text label at a normalised point.
    void addText(const QPointF& point, const QString& text, qint64 nowMs);

    /// Removes strokes that finished fading. Call once per tick.
    void tick(qint64 nowMs);

    void clear();
    bool empty() const { return strokes_.empty() && !drawing_; }
    int strokeCount() const { return static_cast<int>(strokes_.size()); }
    const std::vector<TelestratorStroke>& strokes() const { return strokes_; }

    /// Draws every visible stroke onto `frame` at its own size. Returns the
    /// frame untouched when there is nothing to draw, so the caller can skip a
    /// copy in the common case.
    QImage compose(const QImage& frame, qint64 nowMs) const;

    /// Draws one stroke onto a painter whose coordinate system is the frame.
    static void paintStroke(QPainter& painter, const TelestratorStroke& stroke,
        const QRectF& bounds, float opacity = 1.0F);

    /// Maps a point in widget coordinates to the normalised frame coordinates,
    /// undoing the letterbox bars. Returns false when the point is outside the
    /// picture, so a click on the black bar does not start a stroke.
    static bool mapToFrame(const QPointF& widgetPoint, const QRectF& pictureRect,
        QPointF* normalised);

private:
    TelestratorStroke* last();
    float opacityOf(const TelestratorStroke& stroke, qint64 nowMs) const;

    TelestratorTool tool_ = TelestratorTool::Freehand;
    QColor colour_ = QColor(255, 230, 60);
    int width_ = 4;
    int fadeAfterMs_ = kDefaultFadeAfterMs;
    int fadeMs_ = kDefaultFadeMs;
    std::vector<TelestratorStroke> strokes_;
    bool drawing_ = false;
};

} // namespace mixvera::ui
