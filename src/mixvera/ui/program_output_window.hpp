#pragma once

#include <QImage>
#include <QWidget>

class QScreen;

namespace mixvera::ui {

/// Borderless fullscreen program output. It paints the composed program frame
/// letterboxed into the target display and can hide the cursor for a clean
/// projector / second monitor feed.
class ProgramOutputWindow final : public QWidget {
    Q_OBJECT

public:
    explicit ProgramOutputWindow(QWidget* parent = nullptr);

    void setFrame(const QImage& frame);
    void setScreen(QScreen* screen);
    void setAlwaysOnTop(bool alwaysOnTop);
    void setHideCursor(bool hide);

    /// While drawing is on the window takes the pointer and reports stroke
    /// points normalised to the picture, so an operator can annotate straight
    /// on the projector output.
    void setDrawingEnabled(bool enabled);
    bool drawingEnabled() const { return drawing_; }

    bool alwaysOnTop() const { return alwaysOnTop_; }
    bool hideCursor() const { return hideCursor_; }

signals:
    void strokeStarted(QPointF point);
    void strokeMoved(QPointF point);
    void strokeEnded();

protected:
    void paintEvent(QPaintEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    /// The picture rectangle inside the window, letterbox excluded.
    QRectF pictureRect() const;

    QImage frame_;
    bool alwaysOnTop_ = false;
    bool hideCursor_ = true;
    bool drawing_ = false;
    bool stroking_ = false;
};

} // namespace mixvera::ui
