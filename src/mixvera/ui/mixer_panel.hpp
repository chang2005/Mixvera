#pragma once

#include "mixvera/core/domain_types.hpp"
#include "mixvera/ui/media/audio_engine.hpp"

#include <QFrame>
#include <QString>

#include <array>
#include <map>
#include <string>
#include <vector>

class QLabel;
class QScrollArea;
class QToolButton;
class QWidget;

namespace mixvera::ui {

/// Broadcast style audio mixer dock: vertical channel strips with a fader,
/// mute, solo, pan and a routing row (PGM / AUX 1–5) per channel, plus a master
/// strip and one meter per bus.
class MixerPanel final : public QFrame {
    Q_OBJECT

public:
    explicit MixerPanel(QWidget* parent = nullptr);

    void setChannels(const std::vector<core::InputDescriptor>& inputs,
        const std::vector<core::AudioChannelState>& channels);
    void setMasterLevel(float levelDb);
    /// Per input peak level in dBFS for the channel meters.
    void setChannelLevels(const std::map<std::string, float>& levels);
    /// Pre-fader level and gain reduction, shown next to each channel.
    void setChannelMeters(const std::map<std::string, AudioChannelMeters>& meters);
    /// One entry per bus: index 0 is the master, 1..5 are AUX 1–5.
    void setBusLevels(const std::array<float, core::kAudioBusCount>& levels);
    void setBusStates(const std::array<core::AudioBusState, core::kAudioBusCount>& states);
    void setAudioDeviceStatus(const QString& text, bool active);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

signals:
    void gainChanged(const QString& inputId, float gainDb);
    void muteChanged(const QString& inputId, bool muted);
    void soloChanged(const QString& inputId, bool solo);
    void panChanged(const QString& inputId, float pan);
    void routingChanged(const QString& inputId, std::uint32_t mask);
    /// The whole DSP block for one input, after an edit in the strip's editor.
    void dspChanged(const QString& inputId, const core::AudioChannelDspState& dsp);
    void masterGainChanged(int gainDb);
    void masterMuteChanged(bool muted);
    void busGainChanged(int bus, float gainDb);
    void busMuteChanged(int bus, bool muted);

private:
    void rebuildChannels();
    void updateSoloState();
    void updateRoutingButtons(const QString& inputId, std::uint32_t mask);

    QScrollArea* scroll_ = nullptr;
    QWidget* stripArea_ = nullptr;
    QLabel* deviceLabel_ = nullptr;
    QLabel* soloChip_ = nullptr;
    std::vector<core::InputDescriptor> inputs_;
    std::vector<core::AudioChannelState> channels_;
    QWidget* masterMeter_ = nullptr;
    QLabel* masterDb_ = nullptr;
    std::map<std::string, QWidget*> channelMeters_;
    std::map<std::string, QWidget*> channelPreMeters_;
    std::map<std::string, QLabel*> channelReductions_;
    std::map<std::string, std::vector<QWidget*>> routingButtons_;
    std::array<QWidget*, core::kAudioBusCount> busMeters_ {};
    std::array<QWidget*, core::kAudioBusCount> busFaders_ {};
    std::array<QToolButton*, core::kAudioBusCount> busMutes_ {};
};

} // namespace mixvera::ui
