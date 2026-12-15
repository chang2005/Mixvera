#include "mixvera/ui/media/audio_engine.hpp"

#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSink>
#include <QHostAddress>
#include <QIODevice>
#include <QMediaDevices>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace mixvera::ui {

namespace {

/// Output frames produced per mix tick. 20 ms at 48 kHz keeps latency low
/// without waking the event loop too often.
constexpr int kTickMs = 20;
constexpr int kTickFrames = AudioEngine::kSampleRate * kTickMs / 1000;

/// Largest backlog the programme socket may hold before a tick is skipped.
/// Dropping audio is better than growing the buffer without bound when a
/// consumer stalls.
constexpr qint64 kMaxSocketBacklog = AudioEngine::kSampleRate * 4 * 2;

float dbToLinear(float db)
{
    return std::pow(10.0F, db / 20.0F);
}

float linearToDb(float value)
{
    if (value <= 0.000001F) {
        return -60.0F;
    }
    return std::clamp(20.0F * std::log10(value), -60.0F, 0.0F);
}

float sampleAt(const QAudioFormat& format, const char* base, qsizetype index)
{
    switch (format.sampleFormat()) {
    case QAudioFormat::Float:
        return static_cast<const float*>(static_cast<const void*>(base))[index];
    case QAudioFormat::Int16:
        return static_cast<const qint16*>(static_cast<const void*>(base))[index] / 32768.0F;
    case QAudioFormat::Int32:
        return static_cast<const qint32*>(static_cast<const void*>(base))[index] / 2147483648.0F;
    case QAudioFormat::UInt8:
        return (static_cast<const quint8*>(static_cast<const void*>(base))[index] - 128) / 128.0F;
    default:
        return 0.0F;
    }
}

} // namespace

AudioEngine::AudioEngine(QObject* parent)
    : QObject(parent)
{
}

AudioEngine::~AudioEngine()
{
    stop();
}

void AudioEngine::setChannels(std::vector<core::AudioChannelState> channels)
{
    state_ = std::move(channels);
}

void AudioEngine::setMasterGain(float gainDb)
{
    masterGainDb_ = std::clamp(gainDb, -60.0F, 12.0F);
}

void AudioEngine::setMasterMuted(bool muted)
{
    masterMuted_ = muted;
}

bool AudioEngine::start(QString* error)
{
    if (running()) {
        return true;
    }
    if (!clock_) {
        clock_ = new QElapsedTimer();
        clock_->start();
    }
    timer_ = new QTimer(this);
    timer_->setTimerType(Qt::PreciseTimer);
    timer_->setInterval(kTickMs);
    connect(timer_, &QTimer::timeout, this, &AudioEngine::mix);
    timer_->start();
    if (monitorEnabled_) {
        openSink();
    }
    detail_ = tr("Mix bus %1 Hz stereo").arg(kSampleRate);
    return true;
}

void AudioEngine::stop()
{
    if (timer_) {
        timer_->stop();
        delete timer_;
        timer_ = nullptr;
    }
    closeSink();
    for (auto& [port, feed] : feeds_) {
        for (auto* socket : feed.sockets) {
            socket->disconnectFromHost();
            socket->deleteLater();
        }
        if (feed.server) {
            feed.server->close();
            delete feed.server;
        }
    }
    feeds_.clear();
    channels_.clear();
    channelDb_.clear();
    masterDb_ = -60.0F;
    masterHoldUntilMs_ = 0;
    delete clock_;
    clock_ = nullptr;
}

quint16 AudioEngine::openProgramFeed()
{
    auto* server = new QTcpServer(this);
    Feed feed;
    feed.server = server;
    connect(server, &QTcpServer::newConnection, this, [this, server] {
        while (auto* socket = server->nextPendingConnection()) {
            socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
            Feed& owner = feeds_[server->serverPort()];
            owner.sockets.push_back(socket);
            connect(socket, &QTcpSocket::disconnected, this, [this, server, socket] {
                auto it = feeds_.find(server->serverPort());
                if (it != feeds_.end()) {
                    auto& sockets = it->second.sockets;
                    sockets.erase(std::remove(sockets.begin(), sockets.end(), socket),
                        sockets.end());
                }
                socket->deleteLater();
            });
        }
    });
    if (!server->listen(QHostAddress::LocalHost, 0)) {
        lastError_ = tr("Could not open the audio loopback port: %1")
                         .arg(server->errorString());
        delete server;
        return 0;
    }
    const quint16 port = server->serverPort();
    feeds_[port] = feed;
    return port;
}

void AudioEngine::closeProgramFeed(quint16 port)
{
    const auto it = feeds_.find(port);
    if (it == feeds_.end()) {
        return;
    }
    for (auto* socket : it->second.sockets) {
        socket->flush();
        socket->disconnectFromHost();
    }
    if (it->second.server) {
        it->second.server->close();
        delete it->second.server;
    }
    // The sockets stay in the map entry until their disconnected() handler
    // runs, so they are not deleted while Qt is still flushing them.
    it->second.server = nullptr;
    if (it->second.sockets.empty()) {
        feeds_.erase(it);
    }
}

void AudioEngine::appendConverted(Channel& channel, const QByteArray& data)
{
    const QAudioFormat& format = channel.format;
    const int channels = std::max(1, format.channelCount());
    const int bytesPerSample = format.bytesPerSample();
    if (bytesPerSample <= 0 || channels <= 0) {
        return;
    }
    const qsizetype frames = data.size() / (bytesPerSample * channels);
    if (frames <= 0) {
        return;
    }
    const char* base = data.constData();
    channel.native.reserve(channel.native.size() + frames * 2);
    for (qsizetype frame = 0; frame < frames; ++frame) {
        const qsizetype offset = frame * channels;
        const float left = sampleAt(format, base, offset);
        const float right = channels > 1 ? sampleAt(format, base, offset + 1) : left;
        channel.native.push_back(left);
        channel.native.push_back(right);
    }
}

void AudioEngine::resample(Channel& channel)
{
    const int sourceRate = channel.format.sampleRate();
    const qsizetype nativeFrames = static_cast<qsizetype>(channel.native.size() / 2);
    if (nativeFrames <= 0 || sourceRate <= 0) {
        return;
    }
    const double step = static_cast<double>(sourceRate) / kSampleRate;
    // Keep one frame of headroom so linear interpolation always has a right
    // hand neighbour.
    while (channel.position + 1.0 < static_cast<double>(nativeFrames)) {
        const auto index = static_cast<qsizetype>(channel.position);
        const double fraction = channel.position - static_cast<double>(index);
        for (int side = 0; side < 2; ++side) {
            const float a = channel.native[static_cast<size_t>(index * 2 + side)];
            const float b = channel.native[static_cast<size_t>((index + 1) * 2 + side)];
            channel.ready.push_back(static_cast<float>(a + (b - a) * fraction));
        }
        channel.position += step;
    }

    const auto consumed = static_cast<qsizetype>(channel.position);
    if (consumed > 0) {
        channel.native.erase(channel.native.begin(),
            channel.native.begin() + std::min<qsizetype>(consumed * 2,
                static_cast<qsizetype>(channel.native.size())));
        channel.position -= static_cast<double>(consumed);
    }
}

void AudioEngine::submit(const std::string& inputId, const QAudioFormat& format,
    const QByteArray& data)
{
    if (data.isEmpty() || !format.isValid()) {
        return;
    }
    Channel& channel = channels_[inputId];
    channel.format = format;
    appendConverted(channel, data);
    resample(channel);

    // Guard against a provider that floods faster than real time.
    constexpr size_t kMaxReady = static_cast<size_t>(kSampleRate) * 2 * 4;
    if (channel.ready.size() > kMaxReady) {
        channel.ready.erase(channel.ready.begin(),
            channel.ready.begin() + static_cast<qsizetype>(channel.ready.size() - kMaxReady));
    }
}

void AudioEngine::retain(const std::vector<std::string>& inputIds)
{
    for (auto it = channels_.begin(); it != channels_.end();) {
        const bool keep = std::find(inputIds.begin(), inputIds.end(), it->first)
            != inputIds.end();
        it = keep ? std::next(it) : channels_.erase(it);
    }
    for (auto it = channelDb_.begin(); it != channelDb_.end();) {
        const bool keep = std::find(inputIds.begin(), inputIds.end(), it->first)
            != inputIds.end();
        it = keep ? std::next(it) : channelDb_.erase(it);
    }
}

float AudioEngine::meterLevel(float instantDb, float& heldDb, qint64& holdUntilMs,
    qint64 nowMs) const
{
    // 150 ms hold, then a 6 dB per tick fall. The meter widget applies its own
    // smoothing on top, so the engine value may drop quickly without the
    // needle jumping.
    if (instantDb >= heldDb) {
        heldDb = instantDb;
        holdUntilMs = nowMs + 150;
    } else if (nowMs > holdUntilMs) {
        heldDb = std::max(instantDb, heldDb - 6.0F);
    }
    return heldDb;
}

void AudioEngine::mix()
{

    // How many output frames can be produced without underrunning any channel
    // that currently has data.
    qsizetype frames = -1;
    for (const auto& [id, channel] : channels_) {
        const auto available = static_cast<qsizetype>(channel.ready.size() / 2);
        if (available <= 0) {
            continue;
        }
        frames = frames < 0 ? available : std::min(frames, available);
    }
    if (frames < 0) {
        frames = kTickFrames;
    }
    frames = std::min<qsizetype>(frames, kTickFrames * 4);

    bool anySolo = false;
    for (const auto& channel : state_) {
        if (channel.solo) {
            anySolo = true;
            break;
        }
    }

    std::vector<float> bus(static_cast<size_t>(frames * 2), 0.0F);
    for (auto& [id, channel] : channels_) {
        const auto available = static_cast<qsizetype>(channel.ready.size() / 2);
        const core::AudioChannelState* setting = nullptr;
        for (const auto& candidate : state_) {
            if (candidate.inputId == id) {
                setting = &candidate;
                break;
            }
        }
        float gain = setting ? setting->gainDb : 0.0F;
        const bool muted = setting ? setting->muted : false;
        const bool solo = setting ? setting->solo : false;
        const bool audible = !muted && (!anySolo || solo);
        const float factor = audible ? dbToLinear(gain) : 0.0F;

        float peak = 0.0F;
        const auto usable = std::min(available, frames);
        for (qsizetype frame = 0; frame < usable; ++frame) {
            const float left = channel.ready[static_cast<size_t>(frame * 2)];
            const float right = channel.ready[static_cast<size_t>(frame * 2 + 1)];
            peak = std::max(peak, std::max(std::abs(left), std::abs(right)));
            bus[static_cast<size_t>(frame * 2)] += left * factor;
            bus[static_cast<size_t>(frame * 2 + 1)] += right * factor;
        }
        if (usable > 0) {
            channel.ready.erase(channel.ready.begin(),
                channel.ready.begin() + static_cast<qsizetype>(usable * 2));
        }
        const qint64 now = clock_ ? clock_->elapsed() : 0;
        float& held = channelDb_[id];
        held = meterLevel(linearToDb(peak), held, channel.holdUntilMs, now);
    }

    const float master = masterMuted_ ? 0.0F : dbToLinear(masterGainDb_);
    float masterPeak = 0.0F;
    std::vector<qint16> pcm(static_cast<size_t>(frames * 2), 0);
    for (qsizetype frame = 0; frame < frames; ++frame) {
        for (int side = 0; side < 2; ++side) {
            float value = bus[static_cast<size_t>(frame * 2 + side)] * master;
            value = std::clamp(value, -1.0F, 1.0F);
            masterPeak = std::max(masterPeak, std::abs(value));
            pcm[static_cast<size_t>(frame * 2 + side)]
                = static_cast<qint16>(value * 32767.0F);
        }
    }
    masterDb_ = meterLevel(linearToDb(masterPeak), masterDb_, masterHoldUntilMs_,
        clock_ ? clock_->elapsed() : 0);

    publish(pcm);
}

void AudioEngine::publish(const std::vector<qint16>& frames)
{
    if (frames.empty()) {
        return;
    }
    const auto bytes = static_cast<qint64>(frames.size() * sizeof(qint16));
    const char* data = reinterpret_cast<const char*>(frames.data());

    for (auto& [port, feed] : feeds_) {
        for (auto* socket : feed.sockets) {
            if (socket->state() != QAbstractSocket::ConnectedState) {
                continue;
            }
            if (socket->bytesToWrite() > kMaxSocketBacklog) {
                continue;
            }
            socket->write(data, bytes);
            // Flush immediately: the consumer (ffmpeg) is a separate process,
            // and a blocking UI loop may not return to this event loop.
            socket->flush();
        }
    }

    if (sinkDevice_) {
        const qint64 space = sink_ ? sink_->bytesFree() : 0;
        if (space >= bytes) {
            sinkDevice_->write(data, bytes);
        }
    }
}

bool AudioEngine::setMonitorDevice(const QString& deviceId, bool enabled, QString* error)
{
    monitorDeviceId_ = deviceId;
    monitorEnabled_ = enabled;
    if (!running()) {
        return true;
    }
    if (!enabled) {
        closeSink();
        return true;
    }
    openSink();
    if (!sink_) {
        if (error) {
            *error = lastError_;
        }
        return false;
    }
    return true;
}

void AudioEngine::openSink()
{
    closeSink();
    QAudioDevice device;
    for (const QAudioDevice& candidate : QMediaDevices::audioOutputs()) {
        if (QString::fromUtf8(candidate.id()) == monitorDeviceId_) {
            device = candidate;
            break;
        }
    }
    if (device.isNull()) {
        device = QMediaDevices::defaultAudioOutput();
    }
    if (device.isNull()) {
        lastError_ = tr("No audio output device is available");
        return;
    }

    QAudioFormat format;
    format.setSampleRate(kSampleRate);
    format.setChannelCount(kChannels);
    format.setSampleFormat(QAudioFormat::Int16);
    if (!device.isFormatSupported(format)) {
        format = device.preferredFormat();
        if (format.sampleFormat() != QAudioFormat::Int16) {
            lastError_ = tr("The monitoring device does not accept 16-bit audio");
            return;
        }
    }
    sink_ = new QAudioSink(device, format, this);
    sink_->setBufferSize(kSampleRate * 4 / 2);
    sinkDevice_ = sink_->start();
    if (!sinkDevice_) {
        lastError_ = tr("Could not open %1 for monitoring").arg(device.description());
        delete sink_;
        sink_ = nullptr;
        return;
    }
    detail_ = tr("Monitoring on %1").arg(device.description());
}

void AudioEngine::closeSink()
{
    if (sink_) {
        sink_->stop();
        delete sink_;
        sink_ = nullptr;
    }
    sinkDevice_ = nullptr;
}

AudioEngine& programAudioEngine()
{
    static AudioEngine engine;
    return engine;
}

} // namespace mixvera::ui
