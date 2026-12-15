#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

namespace mixvera::ui {

/// Parses the body of `ffmpeg -hide_banner -encoders` into encoder names.
///
/// The listing is a table of lines such as
/// ` V....D h264_nvenc           NVIDIA NVENC H.264 encoder (codec h264)`.
/// Only the name column is kept; the capability flags are not interpreted.
QStringList parseEncoderList(const QString& output);

/// True for encoders that need a GPU driver and may be listed but still fail
/// to initialise at runtime.
bool isHardwareEncoder(const QString& name);

/// Candidate encoder names for one codec family, best first: hardware first,
/// then the software encoder, then the last-resort MPEG-4 fallback.
QStringList encoderCandidates(const QString& codec);

/// Video encoder arguments shared by recording and every stream target.
/// Emits `-c:v <encoder>` plus the options that encoder actually understands,
/// so the caller never has to know about NVENC/QSV/AMF/x264 differences.
QStringList videoEncoderArguments(const QString& encoder, int bitrateKbps, int fps);

/// Human readable name for a UI message, e.g. "NVENC (H.264)".
QString encoderDisplayName(const QString& name);

/// Probes the local ffmpeg once for the encoders it was built with.
///
/// The probe runs asynchronously because starting a process on the UI thread
/// is exactly what stalled the old recording path. Results are cached for the
/// life of the process: a portable package never gains encoders at runtime.
class EncoderProbe final : public QObject {
    Q_OBJECT

public:
    explicit EncoderProbe(QObject* parent = nullptr);
    ~EncoderProbe() override;

    /// The process-wide probe. Owned by the QCoreApplication instance.
    static EncoderProbe* instance();

    /// Starts the probe unless it already ran or is running.
    void start();
    bool finished() const { return finished_; }

    /// Encoder names the local ffmpeg reports. Empty until finished().
    QStringList encoders() const { return encoders_; }
    bool has(const QString& name) const { return encoders_.contains(name); }

    /// Candidates for one codec family, narrowed to what this ffmpeg offers.
    /// Falls back to the software encoders when the probe could not run.
    QStringList candidates(const QString& codec) const;

    /// Parses a listing synchronously. Only for tests and command line use.
    void ingest(const QString& output);

signals:
    void probed();

private:
    void finish(const QString& output);

    bool started_ = false;
    bool finished_ = false;
    QStringList encoders_;
    QObject* process_ = nullptr;
};

} // namespace mixvera::ui
