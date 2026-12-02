#pragma once

#include <QImage>
#include <QString>
#include <QVector>
#include <QWidget>

namespace mixvera::ui {

struct MultiviewTile {
    QString label;
    QImage image;
    bool program = false;
    bool preview = false;
};

/// MultiView output: large program and preview monitors above a grid of input
/// thumbnails, painted into one borderless window.
class MultiviewWindow final : public QWidget {
    Q_OBJECT

public:
    explicit MultiviewWindow(QWidget* parent = nullptr);

    void setTiles(const QVector<MultiviewTile>& tiles);

protected:
    void paintEvent(QPaintEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    void paintTile(QPainter& painter, const QRectF& rect, const MultiviewTile& tile) const;

    QVector<MultiviewTile> tiles_;
};

} // namespace mixvera::ui
