#include "mixvera/ui/recording_info_dialog.hpp"

#include <QFileInfo>
#include <QFormLayout>
#include <QLabel>
#include <QTimer>
#include <QVBoxLayout>

namespace mixvera::ui {

namespace {

QString elapsedLabel(qint64 milliseconds)
{
    const qint64 seconds = milliseconds / 1000;
    return QString("%1:%2:%3")
        .arg(seconds / 3600, 2, 10, QLatin1Char('0'))
        .arg((seconds / 60) % 60, 2, 10, QLatin1Char('0'))
        .arg(seconds % 60, 2, 10, QLatin1Char('0'));
}

QString sizeLabel(qint64 bytes)
{
    if (bytes >= 1024LL * 1024 * 1024) {
        return QString("%1 GB").arg(bytes / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
    }
    return QString("%1 MB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 1);
}

} // namespace

RecordingInfoDialog::RecordingInfoDialog(Recorder* recorder, QSize canvas, int fps,
    RecordingOptions options, QWidget* parent)
    : QDialog(parent)
    , recorder_(recorder)
    , canvas_(canvas)
    , fps_(fps)
    , options_(options)
{
    setWindowTitle(tr("Recording Information"));
    setMinimumWidth(480);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    auto* title = new QLabel(tr("RECORDING"), this);
    title->setObjectName("cardTitle");
    root->addWidget(title);

    auto* form = new QFormLayout;
    form->setSpacing(8);
    status_ = new QLabel(this);
    file_ = new QLabel(this);
    file_->setWordWrap(true);
    file_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    duration_ = new QLabel(this);
    size_ = new QLabel(this);
    format_ = new QLabel(this);
    canvasLabel_ = new QLabel(this);
    error_ = new QLabel(this);
    error_->setWordWrap(true);
    form->addRow(tr("Status"), status_);
    form->addRow(tr("File"), file_);
    form->addRow(tr("Duration"), duration_);
    form->addRow(tr("Size"), size_);
    form->addRow(tr("Format"), format_);
    form->addRow(tr("Canvas"), canvasLabel_);
    form->addRow(tr("Last Error"), error_);
    root->addLayout(form);

    canvasLabel_->setText(tr("%1 × %2 · %3 fps")
            .arg(canvas_.width())
            .arg(canvas_.height())
            .arg(fps_));
    format_->setText(tr("%1 · H.264 · %2 kbps%3")
            .arg(options_.container.toUpper())
            .arg(options_.bitrateKbps)
            .arg(options_.fragmented ? tr(" · fault tolerant") : QString()));

    timer_ = new QTimer(this);
    timer_->setInterval(500);
    connect(timer_, &QTimer::timeout, this, &RecordingInfoDialog::refresh);
    timer_->start();
    refresh();
}

void RecordingInfoDialog::refresh()
{
    const bool recording = recorder_ && recorder_->recording();
    status_->setText(recording ? tr("Recording") : tr("Not recording"));
    status_->setStyleSheet(recording ? QStringLiteral("color: #ff5a5a; font-weight: 600;")
                                     : QString());
    const QString path = recording ? recorder_->recordingPath() : QString();
    file_->setText(path.isEmpty() ? tr("—") : QFileInfo(path).fileName());
    file_->setToolTip(path);
    duration_->setText(recording ? elapsedLabel(recorder_->recordingMillis()) : QStringLiteral("—"));
    size_->setText(path.isEmpty() ? QStringLiteral("—")
                                  : sizeLabel(QFileInfo(path).size()));
    const QString error = recorder_ ? recorder_->lastError().trimmed() : QString();
    error_->setText(error.isEmpty() ? tr("None") : error);
}

} // namespace mixvera::ui
