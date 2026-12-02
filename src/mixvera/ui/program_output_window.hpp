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

    bool alwaysOnTop() const { return alwaysOnTop_; }
    bool hideCursor() const { return hideCursor_; }

protected:
    void paintEvent(QPaintEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    QImage frame_;
    bool alwaysOnTop_ = false;
    bool hideCursor_ = true;
};

} // namespace mixvera::ui
