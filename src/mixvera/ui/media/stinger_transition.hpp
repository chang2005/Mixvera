#pragma once

#include "mixvera/core/domain_types.hpp"

#include <QByteArray>
#include <QImage>
#include <QObject>
#include <QSize>
#include <QString>

#include <deque>
#include <functional>

class QProcess;

namespace mixvera::ui {

/// Replaces a clip's black background with transparency.
///
/// Most exported stinger clips are plain RGB with a black matte, so the alpha
/// channel ffmpeg writes is fully opaque. Pixels at or below `threshold`
/// luminance are turned transparent with a short ramp so the edge does not
/// alias into a hard cut-out.
QImage keyStingerOnBlack(const QImage& source, int threshold = 26);

/// True once playback has passed the clip's cut point. `cutPointMs` of 0 means
/// half way, which is where most stinger animations cover the screen.
bool stingerCutReached(qint64 elapsedMs, int cutPointMs, int durationMs);

/// Length of a clip in milliseconds, read from ffmpeg's header dump. Returns 0
/// when the length cannot be determined, which the caller shows as unknown
/// rather than guessing.
int probeStingerDurationMs(const QString& path);

/// Plays one stinger clip with its alpha channel intact.
///
/// The existing media providers drop alpha (they read BGRA into RGB32), so the
/// stinger gets its own decoder that asks ffmpeg for RGBA. Frames arrive paced
/// by `-re` at the canvas size and rate, so playback follows the transition
/// clock without a second timer and without buffering the whole clip.
class StingerPlayer final : public QObject {
    Q_OBJECT

public:
    explicit StingerPlayer(QObject* parent = nullptr);
    ~StingerPlayer() override;

    /// Opens the clip. Frames are decoded at `size` (the canvas) and `fps` so
    /// the overlay covers the programme exactly.
    bool open(const QString& path, QSize size, int fps, QString* error);
    void close();
    bool isOpen() const { return !path_.isEmpty(); }
    QString path() const { return path_; }
    QSize size() const { return size_; }

    /// True when the clip's first frame carried real transparency.
    bool hasAlpha() const { return hasAlpha_; }
    /// True once the decoder reached the end of the clip.
    bool finished() const { return finished_; }
    /// Frames decoded so far; the clip's length in frames.
    qint64 framesDecoded() const { return framesDecoded_; }

    /// Whether the clip's own audio is mixed in. Set before open().
    void setAudioMode(core::StingerAudioMode mode) { audioMode_ = mode; }
    /// Receives 48 kHz stereo s16le PCM while the clip plays. Only called when
    /// the audio mode is Clip.
    void setAudioSink(std::function<void(const QByteArray&)> sink);

    /// Starts playback from the first frame. The decoder is paced to real time
    /// by ffmpeg's -re, so the frame index and the caller's elapsed clock line
    /// up without a second timer.
    void restart();

    /// The frame that belongs at `elapsedMs` after restart(). Returns a null
    /// image while the decoder has not produced anything yet, so the caller
    /// keeps the previous frame on screen instead of flashing black.
    QImage frameForElapsed(qint64 elapsedMs);

    /// Feeds raw RGBA frames exactly as the decoder would. Only for tests.
    void feed(const QByteArray& rgba);

signals:
    /// Operator facing notice, e.g. the clip has no alpha channel.
    void message(QString text);

private:
    void startDecoder();
    void startAudio();
    void drain();
    void drainAudio();
    void pushFrame(const QByteArray& rgba, qint64 offset);

    QString path_;
    QSize size_;
    int fps_ = 30;
    core::StingerAudioMode audioMode_ = core::StingerAudioMode::Mute;
    std::function<void(const QByteArray&)> audioSink_;
    QProcess* process_ = nullptr;
    QProcess* audioProcess_ = nullptr;
    QByteArray pending_;
    std::deque<QImage> frames_;
    qint64 firstIndex_ = 0; ///< frame index of frames_.front()
    qint64 framesDecoded_ = 0;
    bool hasAlpha_ = false;
    bool alphaChecked_ = false;
    bool finished_ = false;
    bool warnedNoAlpha_ = false;
};

} // namespace mixvera::ui
