#pragma once

#include "mixvera/core/domain_types.hpp"
#include "mixvera/core/event_bus.hpp"
#include <array>
#include <string>
#include <vector>

namespace mixvera::services {

class AudioService final {
public:
    explicit AudioService(core::EventBus& bus);

    const std::vector<core::AudioChannelState>& channels() const { return channels_; }
    void addChannel(const std::string& inputId);
    void clear();
    bool setGain(const std::string& inputId, float gainDb);
    bool setMuted(const std::string& inputId, bool muted);
    bool setSolo(const std::string& inputId, bool solo);
    bool setMixerMask(const std::string& inputId, std::uint32_t mask);
    bool setPan(const std::string& inputId, float pan);

    /// Replaces one input's EQ / gate / compressor block.
    bool setDsp(const std::string& inputId, const core::AudioChannelDspState& dsp);
    const core::AudioChannelDspState* dsp(const std::string& inputId) const;

    /// AUX send levels. Index 0 is the master bus, which is driven by the
    /// master fader instead, so only indices 1..5 are meaningful here.
    const std::array<core::AudioBusState, core::kAudioBusCount>& buses() const
    {
        return buses_;
    }
    bool setBusGain(core::AudioBus bus, float gainDb);
    bool setBusMuted(core::AudioBus bus, bool muted);

private:
    core::AudioChannelState* find(const std::string& inputId);

    core::EventBus& bus_;
    std::vector<core::AudioChannelState> channels_;
    std::array<core::AudioBusState, core::kAudioBusCount> buses_ {};
};

} // namespace mixvera::services
