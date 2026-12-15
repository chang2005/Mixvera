#include "mixvera/ui/program_output_window.hpp"

#include "mixvera/ui/media/telestrator.hpp"

#include <QKeyEvent>
#include <QMouseEvent>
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

void ProgramOutputWindow::setDrawingEnabled(bool enabled)
{
    if (drawing_ == enabled) {
        return;
    }
    drawing_ = enabled;
    stroking_ = false;
    // A blank cursor keeps the projector clean; while drawing the crosshair is
    // the only pointer the operator gets, so it has to be visible.
    setCursor(enabled ? Qt::CrossCursor : (hideCursor_ ? Qt::BlankCursor : Qt::ArrowCursor));
}

QRectF ProgramOutputWindow::pictureRect() const
{
    if (frame_.isNull()) {
        return QRectF(rect());
    }
    const QSize target = frame_.size().scaled(size(), Qt::KeepAspectRatio);
    return QRectF((width() - target.width()) / 2.0, (height() - target.height()) / 2.0,
        target.width(), target.height());
}

void ProgramOutputWindow::mousePressEvent(QMouseEvent* event)
{
    if (!drawing_ || event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    QPointF normalised;
    if (!Telestrator::mapToFrame(event->position(), pictureRect(), &normalised)) {
        return;
    }
    stroking_ = true;
    emit strokeStarted(normalised);
    event->accept();
}

void ProgramOutputWindow::mouseMoveEvent(QMouseEvent* event)
{
    if (!drawing_ || !stroking_) {
        QWidget::mouseMoveEvent(event);
        return;
    }
    QPointF normalised;
    if (Telestrator::mapToFrame(event->position(), pictureRect(), &normalised)) {
        emit strokeMoved(normalised);
    }
    event->accept();
}

void ProgramOutputWindow::mouseReleaseEvent(QMouseEvent* event)
{
    if (!drawing_ || !stroking_ || event->button() != Qt::LeftButton) {
        QWidget::mouseReleaseEvent(event);
        return;
    }
    stroking_ = false;
    emit strokeEnded();
    event->accept();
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
