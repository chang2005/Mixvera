#pragma once

#include <QByteArray>
#include <QImage>
#include <QVector>

namespace mixvera::ui {

struct ReplayFrame {
    qint64 timeMs = 0;
    QByteArray jpeg;
};

/// Rolling, memory bounded programme history used by the Instant Replay input.
/// Frames are stored as JPEG at a reduced size so a 30 second window stays in
/// the low tens of megabytes instead of several gigabytes of raw BGRA.
class ReplayBuffer final {
public:
    void setEnabled(bool enabled);
    bool enabled() const { return enabled_; }

    void clear();
    void push(const QImage& frame, qint64 nowMs);

    int frameCount() const { return static_cast<int>(frames_.size()); }
    qint64 durationMs() const;
    QVector<ReplayFrame> snapshot() const { return frames_; }

    static QImage decode(const ReplayFrame& frame);

private:
    bool enabled_ = false;
    QVector<ReplayFrame> frames_;
    qint64 lastPushMs_ = -1;
    qint64 maxDurationMs_ = 30000;
    int maxFrames_ = 300;
};

/// Process-wide history fed by the programme bus and read by Instant Replay
/// inputs. Accessed only from the UI thread.
ReplayBuffer& programReplayBuffer();

} // namespace mixvera::ui
