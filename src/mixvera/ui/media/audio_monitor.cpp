#include "mixvera/ui/media/audio_monitor.hpp"

#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSink>
#include <QAudioSource>
#include <QMediaDevices>
#include <QTimer>

#include <algorithm>
#include <cstring>

namespace mixvera::ui {

AudioMonitor::AudioMonitor(QObject* parent)
    : QObject(parent)
{
}

AudioMonitor::~AudioMonitor()
{
    teardown();
}

bool AudioMonitor::start(const QString& inputDeviceId, const QString& outputDeviceId, int volume,
    QString* error)
{
    stop();
    volume_ = std::clamp(volume, 0, 100);

    QAudioDevice inputDevice;
    for (const QAudioDevice& device : QMediaDevices::audioInputs()) {
        if (QString::fromUtf8(device.id()) == inputDeviceId) {
            inputDevice = device;
            break;
        }
    }
    if (inputDevice.isNull()) {
        inputDevice = QMediaDevices::defaultAudioInput();
    }
    QAudioDevice outputDevice;
    for (const QAudioDevice& device : QMediaDevices::audioOutputs()) {
        if (QString::fromUtf8(device.id()) == outputDeviceId) {
            outputDevice = device;
            break;
        }
    }
    if (outputDevice.isNull()) {
        outputDevice = QMediaDevices::defaultAudioOutput();
    }
    if (inputDevice.isNull() || outputDevice.isNull()) {
        lastError_ = tr("No audio input or output device is available");
        if (error) {
            *error = lastError_;
        }
        return false;
    }

    QAudioFormat format;
    format.setSampleRate(48000);
    format.setChannelCount(2);
    format.setSampleFormat(QAudioFormat::Int16);
    if (!inputDevice.isFormatSupported(format)) {
        format = inputDevice.preferredFormat();
    }
    if (!outputDevice.isFormatSupported(format)) {
        format = outputDevice.preferredFormat();
    }
    format.setChannelCount(std::min(2, std::max(1, format.channelCount())));
    format.setSampleFormat(QAudioFormat::Int16);

    source_ = new QAudioSource(inputDevice, format, this);
    sink_ = new QAudioSink(outputDevice, format, this);
    source_->setBufferSize(48000);
    sink_->setBufferSize(96000);
    input_ = source_->start();
    output_ = sink_->start();
    if (!input_ || !output_) {
        lastError_ = tr("Could not open the monitoring audio devices");
        teardown();
        if (error) {
            *error = lastError_;
        }
        return false;
    }
    detail_ = tr("%1 → %2").arg(inputDevice.description(), outputDevice.description());
    timer_ = new QTimer(this);
    timer_->setInterval(20);
    connect(timer_, &QTimer::timeout, this, &AudioMonitor::pump);
    timer_->start();
    return true;
}

void AudioMonitor::stop()
{
    teardown();
    detail_.clear();
}

void AudioMonitor::pump()
{
    if (!input_ || !output_ || !sink_) {
        return;
    }
    const qint64 available = input_->bytesAvailable();
    if (available <= 0) {
        return;
    }
    QByteArray data = input_->read(available);
    if (volume_ < 100) {
        auto* samples = reinterpret_cast<qint16*>(data.data());
        const int count = static_cast<int>(data.size() / sizeof(qint16));
        for (int index = 0; index < count; ++index) {
            samples[index] = static_cast<qint16>(
                static_cast<int>(samples[index]) * volume_ / 100);
        }
    }
    const qint64 space = sink_->bytesFree();
    if (space <= 0) {
        return;
    }
    if (data.size() > space) {
        data.truncate(static_cast<int>(space));
    }
    output_->write(data);
}

void AudioMonitor::teardown()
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
    if (sink_) {
        sink_->stop();
        delete sink_;
        sink_ = nullptr;
    }
    input_ = nullptr;
    output_ = nullptr;
}

} // namespace mixvera::ui
