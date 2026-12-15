#include "mixvera/ui/media/encoder_probe.hpp"

#include "mixvera/ui/media/recorder.hpp"

#include <QCoreApplication>
#include <QProcess>
#include <QRegularExpression>

#include <algorithm>

namespace mixvera::ui {

QStringList parseEncoderList(const QString& output)
{
    QStringList names;
    // The table starts after a header line that ends in "------". Everything
    // before it is banner noise; afterwards each row is
    // " <6 flag chars> <name> <description>".
    static const QRegularExpression row(
        QStringLiteral("^\\s*[VASFXBD.]{6}\\s+(\\S+)"));
    const QStringList lines = output.split(QLatin1Char('\n'));
    bool inTable = false;
    for (const QString& line : lines) {
        if (!inTable) {
            if (line.contains(QLatin1String("------"))) {
                inTable = true;
            }
            continue;
        }
        const auto match = row.match(line);
        if (match.hasMatch()) {
            const QString name = match.captured(1);
            if (!names.contains(name)) {
                names.append(name);
            }
        }
    }
    return names;
}

bool isHardwareEncoder(const QString& name)
{
    return name.endsWith(QLatin1String("_nvenc")) || name.endsWith(QLatin1String("_qsv"))
        || name.endsWith(QLatin1String("_amf")) || name.endsWith(QLatin1String("_vaapi"))
        || name.endsWith(QLatin1String("_videotoolbox"));
}

QStringList encoderCandidates(const QString& codec)
{
    const bool hevc = codec.compare(QLatin1String("hevc"), Qt::CaseInsensitive) == 0
        || codec.compare(QLatin1String("h265"), Qt::CaseInsensitive) == 0;
    if (hevc) {
        return {"hevc_nvenc", "hevc_qsv", "hevc_amf", "libx265", "mpeg4"};
    }
    return {"h264_nvenc", "h264_qsv", "h264_amf", "libx264", "mpeg4"};
}

QString encoderDisplayName(const QString& name)
{
    if (name == QLatin1String("h264_nvenc") || name == QLatin1String("hevc_nvenc")) {
        return QStringLiteral("NVENC (%1)")
            .arg(name.startsWith(QLatin1String("hevc")) ? "HEVC" : "H.264");
    }
    if (name == QLatin1String("h264_qsv") || name == QLatin1String("hevc_qsv")) {
        return QStringLiteral("Quick Sync (%1)")
            .arg(name.startsWith(QLatin1String("hevc")) ? "HEVC" : "H.264");
    }
    if (name == QLatin1String("h264_amf") || name == QLatin1String("hevc_amf")) {
        return QStringLiteral("AMF (%1)")
            .arg(name.startsWith(QLatin1String("hevc")) ? "HEVC" : "H.264");
    }
    if (name == QLatin1String("libx264")) {
        return QStringLiteral("x264");
    }
    if (name == QLatin1String("libx265")) {
        return QStringLiteral("x265");
    }
    if (name == QLatin1String("mpeg4")) {
        return QStringLiteral("MPEG-4");
    }
    return name;
}

QStringList videoEncoderArguments(const QString& encoder, int bitrateKbps, int fps)
{
    const int bitrate = std::clamp(bitrateKbps, 200, 100000);
    const int gop = std::max(1, fps * 2);
    QStringList arguments;
    arguments << "-c:v" << encoder;

    if (encoder.endsWith(QLatin1String("_nvenc"))) {
        // p4 is the middle NVENC preset; "ll" keeps the latency low without
        // the quality hit of the low-latency preset alone.
        arguments << "-preset" << "p4"
                  << "-tune" << "ll"
                  << "-rc" << "cbr"
                  << "-b:v" << QString("%1k").arg(bitrate)
                  << "-maxrate" << QString("%1k").arg(bitrate)
                  << "-bufsize" << QString("%1k").arg(bitrate * 2);
    } else if (encoder.endsWith(QLatin1String("_qsv"))) {
        arguments << "-preset" << "veryfast"
                  << "-b:v" << QString("%1k").arg(bitrate)
                  << "-maxrate" << QString("%1k").arg(bitrate)
                  << "-bufsize" << QString("%1k").arg(bitrate * 2);
    } else if (encoder.endsWith(QLatin1String("_amf"))) {
        arguments << "-quality" << "speed"
                  << "-rc" << "cbr"
                  << "-b:v" << QString("%1k").arg(bitrate)
                  << "-maxrate" << QString("%1k").arg(bitrate)
                  << "-bufsize" << QString("%1k").arg(bitrate * 2);
    } else if (encoder == QLatin1String("libx264") || encoder == QLatin1String("libx265")) {
        arguments << "-preset" << "veryfast"
                  << "-tune" << "zerolatency"
                  << "-b:v" << QString("%1k").arg(bitrate)
                  << "-maxrate" << QString("%1k").arg(bitrate)
                  << "-bufsize" << QString("%1k").arg(bitrate * 2);
    } else {
        // mpeg4 and anything else unknown: bitrate only, no vendor options.
        arguments << "-b:v" << QString("%1k").arg(bitrate);
    }

    arguments << "-g" << QString::number(gop) << "-pix_fmt" << "yuv420p";
    return arguments;
}

EncoderProbe::EncoderProbe(QObject* parent)
    : QObject(parent)
{
}

EncoderProbe::~EncoderProbe() = default;

EncoderProbe* EncoderProbe::instance()
{
    static EncoderProbe* probe = nullptr;
    if (!probe) {
        probe = new EncoderProbe(qApp);
    }
    return probe;
}

void EncoderProbe::start()
{
    if (started_) {
        return;
    }
    started_ = true;

    const QString ffmpeg = findFfmpeg();
    if (ffmpeg.isEmpty()) {
        // No ffmpeg at all: report the software fallbacks so the callers can
        // still build an argument list and fail later with a useful message.
        finish(QString());
        return;
    }

    auto* process = new QProcess(this);
    process_ = process;
    process->setProgram(ffmpeg);
    process->setArguments({"-hide_banner", "-encoders"});
    process->setProcessChannelMode(QProcess::SeparateChannels);
    connect(process, &QProcess::finished, this, [this, process](int, QProcess::ExitStatus) {
        finish(QString::fromUtf8(process->readAllStandardOutput()));
        process->deleteLater();
        process_ = nullptr;
    });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError) {
        finish(QString());
        process->deleteLater();
        process_ = nullptr;
    });
    process->start();
}

void EncoderProbe::finish(const QString& output)
{
    if (finished_) {
        return;
    }
    encoders_ = parseEncoderList(output);
    finished_ = true;
    emit probed();
}

void EncoderProbe::ingest(const QString& output)
{
    started_ = true;
    finish(output);
}

QStringList EncoderProbe::candidates(const QString& codec) const
{
    const QStringList all = encoderCandidates(codec);
    if (encoders_.isEmpty()) {
        // Probe failed or never ran: only trust the encoders that ship with
        // every ffmpeg build.
        QStringList safe;
        for (const QString& name : all) {
            if (!isHardwareEncoder(name)) {
                safe.append(name);
            }
        }
        return safe;
    }
    QStringList available;
    for (const QString& name : all) {
        if (encoders_.contains(name)) {
            available.append(name);
        }
    }
    // mpeg4 is always present in practice; keep it as the last resort even if
    // the listing could not be read.
    if (available.isEmpty()) {
        available = {"libx264", "mpeg4"};
    }
    return available;
}

} // namespace mixvera::ui
