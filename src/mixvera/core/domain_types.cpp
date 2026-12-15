#include "mixvera/core/domain_types.hpp"

#include <algorithm>

namespace mixvera::core {

namespace {

struct KindName {
    InputKind kind;
    const char* key;
    const char* label;
    bool audio;
};

const KindName kKinds[] = {
    {InputKind::Unknown, "unknown", "Unknown", false},
    {InputKind::TestPattern, "test-pattern", "Test Pattern", false},
    {InputKind::ScreenCapture, "screen", "Screen Capture", true},
    {InputKind::WindowCapture, "window", "Window Capture", true},
    {InputKind::Camera, "camera", "Camera", true},
    {InputKind::Image, "image", "Image", false},
    {InputKind::MediaFile, "media", "Media File", true},
    {InputKind::Photos, "photos", "Photos", false},
    {InputKind::ImageSequence, "image-sequence", "Image Sequence", false},
    {InputKind::VideoPlaylist, "video-playlist", "Video Playlist", true},
    {InputKind::VideoDelay, "video-delay", "Video Delay", true},
    {InputKind::Title, "title", "Title", false},
    {InputKind::Color, "color", "Colour", false},
    {InputKind::Scene, "scene", "Scene", false},
    {InputKind::DeckLink, "decklink", "DeckLink", true},
    {InputKind::Ndi, "ndi", "NDI", true},
    {InputKind::Stream, "stream", "Stream / SRT", true},
    {InputKind::Dvd, "dvd", "DVD", true},
    {InputKind::PowerPoint, "powerpoint", "PowerPoint", false},
    {InputKind::VirtualSet, "virtual-set", "Virtual Set", false},
    {InputKind::Browser, "browser", "Web Browser", true},
    {InputKind::Replay, "replay", "Instant Replay", true},
};

const KindName* findKind(InputKind kind)
{
    for (const auto& entry : kKinds) {
        if (entry.kind == kind) {
            return &entry;
        }
    }
    return nullptr;
}

const KindName* findKey(const std::string& key)
{
    for (const auto& entry : kKinds) {
        if (key == entry.key) {
            return &entry;
        }
    }
    return nullptr;
}

} // namespace

const char* inputKindKey(InputKind kind)
{
    const auto* entry = findKind(kind);
    return entry ? entry->key : "unknown";
}

InputKind inputKindFromKey(const std::string& key)
{
    const auto* entry = findKey(key);
    return entry ? entry->kind : InputKind::Unknown;
}

const char* inputKindLabel(InputKind kind)
{
    const auto* entry = findKind(kind);
    return entry ? entry->label : "Unknown";
}

bool inputKindHasAudio(InputKind kind)
{
    const auto* entry = findKind(kind);
    return entry ? entry->audio : false;
}

const char* transitionKindKey(TransitionKind kind)
{
    switch (kind) {
    case TransitionKind::Cut:
        return "cut";
    case TransitionKind::Fade:
        return "fade";
    case TransitionKind::Wipe:
        return "wipe";
    case TransitionKind::Slide:
        return "slide";
    case TransitionKind::Zoom:
        return "zoom";
    case TransitionKind::Fly:
        return "fly";
    case TransitionKind::Cube:
        return "cube";
    case TransitionKind::Stinger:
        return "stinger";
    }
    return "fade";
}

const char* audioBusName(AudioBus bus)
{
    switch (bus) {
    case AudioBus::Master:
        return "PGM";
    case AudioBus::Aux1:
        return "AUX 1";
    case AudioBus::Aux2:
        return "AUX 2";
    case AudioBus::Aux3:
        return "AUX 3";
    case AudioBus::Aux4:
        return "AUX 4";
    case AudioBus::Aux5:
        return "AUX 5";
    }
    return "PGM";
}

std::string audioBusKey(AudioBus bus)
{
    switch (bus) {
    case AudioBus::Master:
        return "master";
    case AudioBus::Aux1:
        return "aux1";
    case AudioBus::Aux2:
        return "aux2";
    case AudioBus::Aux3:
        return "aux3";
    case AudioBus::Aux4:
        return "aux4";
    case AudioBus::Aux5:
        return "aux5";
    }
    return "master";
}

AudioBus audioBusFromKey(const std::string& key)
{
    if (key == "aux1") {
        return AudioBus::Aux1;
    }
    if (key == "aux2") {
        return AudioBus::Aux2;
    }
    if (key == "aux3") {
        return AudioBus::Aux3;
    }
    if (key == "aux4") {
        return AudioBus::Aux4;
    }
    if (key == "aux5") {
        return AudioBus::Aux5;
    }
    return AudioBus::Master;
}

TransitionKind transitionKindFromKey(const std::string& key)
{
    if (key == "cut") {
        return TransitionKind::Cut;
    }
    if (key == "wipe") {
        return TransitionKind::Wipe;
    }
    if (key == "slide") {
        return TransitionKind::Slide;
    }
    if (key == "zoom") {
        return TransitionKind::Zoom;
    }
    if (key == "fly") {
        return TransitionKind::Fly;
    }
    if (key == "cube") {
        return TransitionKind::Cube;
    }
    if (key == "stinger") {
        return TransitionKind::Stinger;
    }
    return TransitionKind::Fade;
}

const char* transitionKindLabel(TransitionKind kind)
{
    switch (kind) {
    case TransitionKind::Cut:
        return "Cut";
    case TransitionKind::Fade:
        return "Fade";
    case TransitionKind::Wipe:
        return "Wipe";
    case TransitionKind::Slide:
        return "Slide";
    case TransitionKind::Zoom:
        return "Zoom";
    case TransitionKind::Fly:
        return "Fly";
    case TransitionKind::Cube:
        return "Cube";
    case TransitionKind::Stinger:
        return "Stinger";
    }
    return "Fade";
}

const char* stingerAudioModeKey(StingerAudioMode mode)
{
    return mode == StingerAudioMode::Clip ? "clip" : "mute";
}

StingerAudioMode stingerAudioModeFromKey(const std::string& key)
{
    return key == "clip" ? StingerAudioMode::Clip : StingerAudioMode::Mute;
}

const char* dataSourceKindKey(DataSourceKind kind)
{
    switch (kind) {
    case DataSourceKind::File:
        return "file";
    case DataSourceKind::Http:
        return "http";
    case DataSourceKind::Literal:
        break;
    }
    return "literal";
}

DataSourceKind dataSourceKindFromKey(const std::string& key)
{
    if (key == "file") {
        return DataSourceKind::File;
    }
    if (key == "http") {
        return DataSourceKind::Http;
    }
    return DataSourceKind::Literal;
}

} // namespace mixvera::core