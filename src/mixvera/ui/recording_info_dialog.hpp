#pragma once

#include "mixvera/ui/media/recorder.hpp"

#include <QDialog>
#include <QSize>

class QLabel;
class QTimer;

namespace mixvera::ui {

/// Read-only recording monitor: file, elapsed time, size, format and the last
/// ffmpeg error. Refreshes twice a second while the window is open.
class RecordingInfoDialog final : public QDialog {
    Q_OBJECT

public:
    RecordingInfoDialog(Recorder* recorder, QSize canvas, int fps,
        RecordingOptions options, QWidget* parent = nullptr);

private:
    void refresh();

    Recorder* recorder_ = nullptr;
    QSize canvas_;
    int fps_ = 30;
    RecordingOptions options_;
    QLabel* status_ = nullptr;
    QLabel* file_ = nullptr;
    QLabel* duration_ = nullptr;
    QLabel* size_ = nullptr;
    QLabel* format_ = nullptr;
    QLabel* canvasLabel_ = nullptr;
    QLabel* error_ = nullptr;
    QTimer* timer_ = nullptr;
};

} // namespace mixvera::ui
