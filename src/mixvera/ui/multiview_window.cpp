#include "mixvera/ui/multiview_window.hpp"

#include <QFont>
#include <QKeyEvent>
#include <QPainter>
#include <QPaintEvent>

#include <algorithm>
#include <cmath>

namespace mixvera::ui {

MultiviewWindow::MultiviewWindow(QWidget* parent)
    : QWidget(parent, Qt::Window)
{
    setObjectName("multiviewWindow");
    setWindowTitle(tr("Mixvera MultiView"));
    setAttribute(Qt::WA_OpaquePaintEvent);
    setFocusPolicy(Qt::StrongFocus);
    resize(1280, 800);
    setMinimumSize(720, 480);
}

void MultiviewWindow::setTiles(const QVector<MultiviewTile>& tiles)
{
    tiles_ = tiles;
    update();
}

void MultiviewWindow::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.fillRect(rect(), QColor("#050608"));

    painter.setPen(QColor("#e6e9ef"));
    QFont header = painter.font();
    header.setBold(true);
    header.setPointSizeF(header.pointSizeF() + 2.0);
    painter.setFont(header);
    painter.drawText(QRectF(16, 8, width() - 32, 26), Qt::AlignLeft | Qt::AlignVCenter,
        tr("MULTIVIEW"));
    painter.setPen(QColor("#8b93a3"));
    QFont hint = painter.font();
    hint.setBold(false);
    hint.setPointSizeF(std::max(7.0, hint.pointSizeF() - 2.0));
    painter.setFont(hint);
    painter.drawText(QRectF(16, 8, width() - 32, 26), Qt::AlignRight | Qt::AlignVCenter,
        tr("ESC to close"));

    if (tiles_.isEmpty()) {
        painter.setPen(QColor("#8b93a3"));
        painter.drawText(rect(), Qt::AlignCenter, tr("No inputs"));
        return;
    }

    const qreal gap = 8.0;
    const QRectF content(12.0, 40.0, width() - 24.0, height() - 52.0);
    const qreal topHeight = content.height() * 0.62;
    const int topCount = std::min(2, static_cast<int>(tiles_.size()));
    const qreal topWidth = (content.width() - gap * (topCount - 1)) / topCount;
    for (int index = 0; index < topCount; ++index) {
        const QRectF rect(content.left() + index * (topWidth + gap), content.top(), topWidth,
            topHeight);
        paintTile(painter, rect, tiles_.at(index));
    }

    const int remaining = static_cast<int>(tiles_.size()) - topCount;
    if (remaining <= 0) {
        return;
    }
    const int columns = 4;
    const int rows = static_cast<int>(std::ceil(remaining / static_cast<double>(columns)));
    const qreal bottomTop = content.top() + topHeight + gap;
    const qreal bottomHeight = content.bottom() - bottomTop;
    const qreal cellWidth = (content.width() - gap * (columns - 1)) / columns;
    const qreal cellHeight = (bottomHeight - gap * (rows - 1)) / rows;
    for (int index = 0; index < remaining; ++index) {
        const int column = index % columns;
        const int row = index / columns;
        const QRectF rect(content.left() + column * (cellWidth + gap),
            bottomTop + row * (cellHeight + gap), cellWidth, cellHeight);
        paintTile(painter, rect, tiles_.at(topCount + index));
    }
}

void MultiviewWindow::paintTile(QPainter& painter, const QRectF& rect,
    const MultiviewTile& tile) const
{
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor("#0b0d12"));
    painter.drawRoundedRect(rect, 6.0, 6.0);

    const QRectF imageRect = rect.adjusted(4.0, 4.0, -4.0, -26.0);
    if (!tile.image.isNull()) {
        const QSizeF target = tile.image.size().scaled(imageRect.size().toSize(),
            Qt::KeepAspectRatio);
        const QRectF destination(imageRect.center().x() - target.width() / 2.0,
            imageRect.center().y() - target.height() / 2.0, target.width(), target.height());
        painter.drawImage(destination, tile.image);
    } else {
        painter.setPen(QColor("#5b6272"));
        painter.drawText(imageRect, Qt::AlignCenter, tr("No signal"));
    }

    QColor border("#2a2f3a");
    if (tile.program) {
        border = QColor("#39d353");
    } else if (tile.preview) {
        border = QColor("#ff9f43");
    }
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(border, tile.program || tile.preview ? 2.5 : 1.0));
    painter.drawRoundedRect(rect, 6.0, 6.0);

    const QRectF labelRect(rect.left() + 6.0, rect.bottom() - 24.0, rect.width() - 12.0, 20.0);
    painter.setPen(QColor("#e6e9ef"));
    QFont font = painter.font();
    font.setBold(false);
    font.setPointSizeF(std::max(7.0, font.pointSizeF() - 1.0));
    painter.setFont(font);
    QString label = tile.label;
    if (tile.program) {
        label = tr("PGM · %1").arg(label);
    } else if (tile.preview) {
        label = tr("PVW · %1").arg(label);
    }
    painter.drawText(labelRect, Qt::AlignLeft | Qt::AlignVCenter, label);
}

void MultiviewWindow::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape) {
        close();
        return;
    }
    QWidget::keyPressEvent(event);
}

} // namespace mixvera::ui
