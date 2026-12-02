#include "mixvera/ui/media/replay_buffer.hpp"

#include <QBuffer>
#include <QImageWriter>
#include <QSize>

#include <algorithm>

namespace mixvera::ui {

namespace {
constexpr qint64 kFrameIntervalMs = 100;
constexpr int kMaxWidth = 960;
constexpr int kMaxHeight = 540;
} // namespace

void ReplayBuffer::setEnabled(bool enabled)
{
    enabled_ = enabled;
    if (!enabled_) {
        clear();
    }
}

void ReplayBuffer::clear()
{
    frames_.clear();
    lastPushMs_ = -1;
}

void ReplayBuffer::push(const QImage& frame, qint64 nowMs)
{
    if (!enabled_ || frame.isNull()) {
        return;
    }
    if (lastPushMs_ >= 0 && nowMs - lastPushMs_ < kFrameIntervalMs) {
        return;
    }
    lastPushMs_ = nowMs;

    QImage image = frame;
    if (image.width() > kMaxWidth || image.height() > kMaxHeight) {
        image = image.scaled(kMaxWidth, kMaxHeight, Qt::KeepAspectRatio,
            Qt::SmoothTransformation);
    }
    if (image.format() != QImage::Format_RGB32) {
        image = image.convertToFormat(QImage::Format_RGB32);
    }

    QByteArray jpeg;
    QBuffer buffer(&jpeg);
    if (!buffer.open(QIODevice::WriteOnly)) {
        return;
    }
    QImageWriter writer(&buffer, "JPG");
    writer.setQuality(76);
    if (!writer.write(image) || jpeg.isEmpty()) {
        return;
    }

    frames_.append({nowMs, jpeg});
    while (static_cast<int>(frames_.size()) > maxFrames_
        || (frames_.size() > 1 && durationMs() > maxDurationMs_)) {
        frames_.removeFirst();
    }
}

qint64 ReplayBuffer::durationMs() const
{
    if (frames_.size() < 2) {
        return 0;
    }
    return frames_.back().timeMs - frames_.front().timeMs;
}

QImage ReplayBuffer::decode(const ReplayFrame& frame)
{
    return QImage::fromData(frame.jpeg, "JPG");
}

ReplayBuffer& programReplayBuffer()
{
    static ReplayBuffer buffer;
    return buffer;
}

} // namespace mixvera::ui
