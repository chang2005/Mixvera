#include "mixvera/ui/media/media_audio.hpp"

#include <QAudioBuffer>
#include <QAudioBufferOutput>
#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSource>
#include <QMediaDevices>
#include <QMediaPlayer>
#include <QTimer>

#include <algorithm>

namespace mixvera::ui {

MediaAudioTap::MediaAudioTap(QMediaPlayer* player, std::string inputId, AudioEngine* engine,
    QObject* parent)
    : QObject(parent)
    , inputId_(std::move(inputId))
    , engine_(engine)
{
    attach(player);
}

MediaAudioTap::~MediaAudioTap() = default;

void MediaAudioTap::attach(QMediaPlayer* player)
{
    if (!player || !engine_) {
        return;
    }
    if (!output_) {
        output_ = new QAudioBufferOutput(this);
        connect(output_, &QAudioBufferOutput::audioBufferReceived, this,
            &MediaAudioTap::handleBuffer);
    }
    player->setAudioBufferOutput(output_);
}

void MediaAudioTap::handleBuffer(const QAudioBuffer& buffer)
{
    if (!engine_ || !buffer.isValid() || buffer.byteCount() <= 0) {
        return;
    }
    const QAudioFormat format = buffer.format();
    const char* data = buffer.constData<char>();
    engine_->submit(inputId_, format, QByteArray(data, buffer.byteCount()));
}

DeviceAudioCapture::DeviceAudioCapture(std::string inputId, AudioEngine* engine, QObject* parent)
    : QObject(parent)
    , inputId_(std::move(inputId))
    , engine_(engine)
{
}

DeviceAudioCapture::~DeviceAudioCapture()
{
    stop();
}

bool DeviceAudioCapture::start(const QString& deviceId, QString* error)
{
    stop();
    if (!engine_) {
        lastError_ = tr("No audio engine");
        if (error) {
            *error = lastError_;
        }
        return false;
    }

    QAudioDevice device;
    for (const QAudioDevice& candidate : QMediaDevices::audioInputs()) {
        if (QString::fromUtf8(candidate.id()) == deviceId) {
            device = candidate;
            break;
        }
    }
    if (device.isNull()) {
        device = QMediaDevices::defaultAudioInput();
    }
    if (device.isNull()) {
        lastError_ = tr("No audio input device is available");
        if (error) {
            *error = lastError_;
        }
        return false;
    }

    format_.setSampleRate(AudioEngine::kSampleRate);
    format_.setChannelCount(AudioEngine::kChannels);
    format_.setSampleFormat(QAudioFormat::Int16);
    if (!device.isFormatSupported(format_)) {
        format_ = device.preferredFormat();
        if (format_.sampleFormat() != QAudioFormat::Int16) {
            lastError_ = tr("%1 does not offer 16-bit audio").arg(device.description());
            if (error) {
                *error = lastError_;
            }
            return false;
        }
    }

    source_ = new QAudioSource(device, format_, this);
    source_->setBufferSize(format_.bytesPerFrame() * 4800);
    device_ = source_->start();
    if (!device_) {
        lastError_ = tr("Could not open %1").arg(device.description());
        delete source_;
        source_ = nullptr;
        if (error) {
            *error = lastError_;
        }
        return false;
    }
    detail_ = device.description();

    timer_ = new QTimer(this);
    timer_->setInterval(20);
    connect(timer_, &QTimer::timeout, this, &DeviceAudioCapture::pump);
    timer_->start();
    return true;
}

void DeviceAudioCapture::stop()
{
    if (timer_) {
        timer_->stop();
        delete timer_;
        timer_ = nullptr;
    }
    if (source_) {
        source_->stop();
        delete source_;
        source_ = nullptr;
    }
    device_ = nullptr;
}

void DeviceAudioCapture::pump()
{
    if (!device_ || !engine_) {
        return;
    }
    const qint64 available = device_->bytesAvailable();
    if (available < format_.bytesPerFrame()) {
        return;
    }
    const QByteArray data = device_->read(available);
    if (!data.isEmpty()) {
        engine_->submit(inputId_, format_, data);
    }
}

} // namespace mixvera::ui
