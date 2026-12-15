#pragma once

#include "mixvera/ui/media/audio_engine.hpp"

#include <QAudioFormat>
#include <QByteArray>
#include <QObject>
#include <QString>

#include <string>

class QAudioBuffer;
class QAudioBufferOutput;
class QAudioSource;
class QIODevice;
class QMediaPlayer;
class QTimer;

namespace mixvera::ui {

/// Decoded audio tap for a QMediaPlayer based provider.
///
/// A QAudioBufferOutput is attached to the player; the sink stays muted so the
/// same audio never plays twice. Buffers are handed to AudioEngine under the
/// input id, which applies gain / mute / solo and sums them into the programme
/// bus.
class MediaAudioTap final : public QObject {
    Q_OBJECT

public:
    MediaAudioTap(QMediaPlayer* player, std::string inputId, AudioEngine* engine,
        QObject* parent = nullptr);
    ~MediaAudioTap() override;

    void attach(QMediaPlayer* player);

private:
    void handleBuffer(const QAudioBuffer& buffer);

    QAudioBufferOutput* output_ = nullptr;
    std::string inputId_;
    AudioEngine* engine_ = nullptr;
};

/// Captures one audio input device into AudioEngine. Used by camera inputs and
/// by the standalone Audio Input source, which share the same WASAPI capture
/// path through Qt Multimedia.
class DeviceAudioCapture final : public QObject {
    Q_OBJECT

public:
    DeviceAudioCapture(std::string inputId, AudioEngine* engine, QObject* parent = nullptr);
    ~DeviceAudioCapture() override;

    bool start(const QString& deviceId, QString* error = nullptr);
    void stop();
    bool active() const { return source_ != nullptr; }
    QString detail() const { return detail_; }
    QString lastError() const { return lastError_; }

private:
    void pump();

    std::string inputId_;
    AudioEngine* engine_ = nullptr;
    QAudioSource* source_ = nullptr;
    QIODevice* device_ = nullptr;
    QTimer* timer_ = nullptr;
    QAudioFormat format_;
    QString detail_;
    QString lastError_;
};

} // namespace mixvera::ui
