#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>

class QAudioSink;
class QAudioSource;
class QIODevice;
class QTimer;

namespace mixvera::ui {

/// Routes the selected input device to an output device for headphone
/// monitoring. This is deliberately independent of the programme mix: the
/// AudioService still owns gain/mute for the future audio engine.
class AudioMonitor final : public QObject {
    Q_OBJECT

public:
    explicit AudioMonitor(QObject* parent = nullptr);
    ~AudioMonitor() override;

    bool start(const QString& inputDeviceId, const QString& outputDeviceId, int volume,
        QString* error);
    void stop();
    bool active() const { return source_ != nullptr && sink_ != nullptr; }
    QString detail() const { return detail_; }
    QString lastError() const { return lastError_; }

private:
    void pump();
    void teardown();

    QAudioSource* source_ = nullptr;
    QAudioSink* sink_ = nullptr;
    QIODevice* input_ = nullptr;
    QIODevice* output_ = nullptr;
    QTimer* timer_ = nullptr;
    int volume_ = 100;
    QString detail_;
    QString lastError_;
};

} // namespace mixvera::ui
