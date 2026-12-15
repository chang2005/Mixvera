#include "mixvera/services/audio_service.hpp"
#include <algorithm>

namespace mixvera::services {

AudioService::AudioService(core::EventBus& bus)
    : bus_(bus)
{
}

core::AudioChannelState* AudioService::find(const std::string& inputId)
{
    auto it = std::find_if(channels_.begin(), channels_.end(), [&](const auto& channel) {
        return channel.inputId == inputId;
    });
    return it == channels_.end() ? nullptr : &*it;
}

void AudioService::clear()
{
    channels_.clear();
    bus_.publish({"audio/channels_cleared", ""});
}

void AudioService::addChannel(const std::string& inputId)
{
    if (find(inputId) == nullptr) {
        channels_.push_back({inputId, 0.0F, 0.0F, false, 1, false});
        bus_.publish({"audio/channel_added", inputId});
    }
}

bool AudioService::setGain(const std::string& inputId, float gainDb)
{
    auto* channel = find(inputId);
    if (!channel) {
        return false;
    }
    channel->gainDb = std::clamp(gainDb, -60.0F, 12.0F);
    bus_.publish({"audio/gain_changed", inputId + ":" + std::to_string(channel->gainDb)});
    return true;
}

bool AudioService::setMuted(const std::string& inputId, bool muted)
{
    auto* channel = find(inputId);
    if (!channel) {
        return false;
    }
    channel->muted = muted;
    bus_.publish({"audio/mute_changed", inputId + ":" + (muted ? "1" : "0")});
    return true;
}

bool AudioService::setSolo(const std::string& inputId, bool solo)
{
    auto* channel = find(inputId);
    if (!channel) {
        return false;
    }
    channel->solo = solo;
    bus_.publish({"audio/solo_changed", inputId + ":" + (solo ? "1" : "0")});
    return true;
}

bool AudioService::setMixerMask(const std::string& inputId, std::uint32_t mask)
{
    auto* channel = find(inputId);
    if (!channel) {
        return false;
    }
    channel->mixerMask = mask & 0x3F;
    bus_.publish({"audio/routing_changed", inputId});
    return true;
}

bool AudioService::setPan(const std::string& inputId, float pan)
{
    auto* channel = find(inputId);
    if (!channel) {
        return false;
    }
    channel->pan = std::clamp(pan, -1.0F, 1.0F);
    bus_.publish({"audio/pan_changed", inputId});
    return true;
}

bool AudioService::setDsp(const std::string& inputId, const core::AudioChannelDspState& dsp)
{
    auto* channel = find(inputId);
    if (!channel) {
        return false;
    }
    channel->dsp = dsp;
    bus_.publish({"audio/dsp_changed", inputId});
    return true;
}

const core::AudioChannelDspState* AudioService::dsp(const std::string& inputId) const
{
    const auto it = std::find_if(channels_.begin(), channels_.end(),
        [&](const auto& channel) { return channel.inputId == inputId; });
    return it == channels_.end() ? nullptr : &it->dsp;
}

bool AudioService::setBusGain(core::AudioBus bus, float gainDb)
{
    const auto index = static_cast<size_t>(bus);
    if (index == 0 || index >= buses_.size()) {
        return false;
    }
    buses_[index].gainDb = std::clamp(gainDb, -60.0F, 12.0F);
    bus_.publish({"audio/bus_changed", core::audioBusKey(bus)});
    return true;
}

bool AudioService::setBusMuted(core::AudioBus bus, bool muted)
{
    const auto index = static_cast<size_t>(bus);
    if (index == 0 || index >= buses_.size()) {
        return false;
    }
    buses_[index].muted = muted;
    bus_.publish({"audio/bus_changed", core::audioBusKey(bus)});
    return true;
}

} // namespace mixvera::services
