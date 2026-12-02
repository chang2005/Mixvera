#include "mixvera/ui/program_output_window.hpp"

#include <QKeyEvent>
#include <QPainter>
#include <QScreen>
#include <QWindow>

namespace mixvera::ui {

ProgramOutputWindow::ProgramOutputWindow(QWidget* parent)
    : QWidget(parent, Qt::Window | Qt::FramelessWindowHint)
{
    setObjectName("programOutputWindow");
    setWindowTitle(tr("Mixvera Output"));
    setAttribute(Qt::WA_OpaquePaintEvent);
    setFocusPolicy(Qt::StrongFocus);
    resize(1280, 720);
    setCursor(Qt::BlankCursor);
}

void ProgramOutputWindow::setFrame(const QImage& frame)
{
    frame_ = frame;
    update();
}

void ProgramOutputWindow::setScreen(QScreen* screen)
{
    if (!screen) {
        return;
    }
    setGeometry(screen->geometry());
    if (auto* handle = windowHandle()) {
        handle->setScreen(screen);
    }
    if (isVisible()) {
        showFullScreen();
    }
}

void ProgramOutputWindow::setAlwaysOnTop(bool alwaysOnTop)
{
    if (alwaysOnTop_ == alwaysOnTop) {
        return;
    }
    alwaysOnTop_ = alwaysOnTop;
    const bool wasVisible = isVisible();
    setWindowFlag(Qt::WindowStaysOnTopHint, alwaysOnTop);
    if (wasVisible) {
        showFullScreen();
    }
}

void ProgramOutputWindow::setHideCursor(bool hide)
{
    hideCursor_ = hide;
    setCursor(hide ? Qt::BlankCursor : Qt::ArrowCursor);
}

void ProgramOutputWindow::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.fillRect(rect(), Qt::black);
    if (frame_.isNull()) {
        return;
    }
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    const QSize target = frame_.size().scaled(size(), Qt::KeepAspectRatio);
    const QRect destination((width() - target.width()) / 2,
        (height() - target.height()) / 2, target.width(), target.height());
    painter.drawImage(destination, frame_);
}

void ProgramOutputWindow::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape) {
        close();
        return;
    }
    QWidget::keyPressEvent(event);
}

} // namespace mixvera::ui
