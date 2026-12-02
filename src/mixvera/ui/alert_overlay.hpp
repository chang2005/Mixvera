#pragma once

#include <QColor>
#include <QImage>
#include <QString>

namespace mixvera::ui {

/// Programme overlay used by the Alerts page, Activators, Scripting and the
/// web remote. It draws a fading banner without touching the project file.
class AlertOverlay final {
public:
    /// Shows the banner on the given overlay layer (1 = top, 4 = bottom).
    void show(const QString& text, int durationMs, const QColor& colour, int layer = 4);
    void clear();
    bool active() const;
    QImage compose(const QImage& frame);
    QString text() const { return text_; }

private:
    QString text_;
    QColor colour_ = QColor("#ffcc33");
    int layer_ = 4;
    qint64 endMs_ = 0;
    qint64 startMs_ = 0;
};

} // namespace mixvera::ui
