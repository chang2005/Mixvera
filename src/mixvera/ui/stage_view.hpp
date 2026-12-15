#pragma once

#include <QImage>
#include <QPointF>
#include <QString>
#include <QWidget>

namespace mixvera::ui {

/// A monitor showing a composed canvas. Paint only: the main window decides
/// what to render, which keeps PGM, PVW and record in sync from one tick.
///
/// The one thing it reports back is pointer input: when the telestrator is
/// active it turns mouse presses, drags and releases into points normalised to
/// the picture (the letterbox bars excluded), so the strokes land on the same
/// part of the frame whatever size the monitor is drawn at.
class StageView final : public QWidget {
    Q_OBJECT

public:
    enum class Role {
        Program,
        Preview,
    };

    explicit StageView(Role role, QWidget* parent = nullptr);

    void setFrame(const QImage& frame);
    const QImage& frame() const { return frame_; }
    void setSourceName(const QString& name);
    void setTransition(float position);
    void setLive(bool live);

    /// When true the widget takes the pointer and emits stroke points; the
    /// normal click-to-select behaviour is off, so a stroke never changes what
    /// is on air.
    void setDrawingEnabled(bool enabled);
    bool drawingEnabled() const { return drawing_; }

    /// The picture rectangle inside the widget, in widget coordinates. The
    /// frame is letterboxed inside the area below the title strip.
    QRectF pictureRect() const;

    QSize sizeHint() const override { return QSize(960, 540); }
    QSize minimumSizeHint() const override { return QSize(320, 180); }

signals:
    /// Normalised to the picture: (0,0) top left, (1,1) bottom right.
    void strokeStarted(QPointF point);
    void strokeMoved(QPointF point);
    void strokeEnded();

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    Role role_;
    QImage frame_;
    QString sourceName_;
    float transition_ = 0.0F;
    bool live_ = true;
    bool drawing_ = false;
    bool stroking_ = false;
};

} // namespace mixvera::ui
