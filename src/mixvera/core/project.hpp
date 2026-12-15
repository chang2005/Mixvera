#pragma once

#include "mixvera/core/domain_types.hpp"
#include "mixvera/core/json_document.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace mixvera::core {

/// Per-input audio state that is not part of the input descriptor itself:
/// pan, the bus routing mask and the DSP block. Gain and mute stay on the
/// descriptor so an older Mixvera still opens the project with usable levels.
struct AudioMixState {
    std::string inputId;
    float pan = 0.0F;
    std::uint32_t mixerMask = 1;
    AudioChannelDspState dsp;
};

/// One stream destination. Every target owns its resolution, frame rate,
/// bitrate and encoder preference so a 1080p RTMP push and a 720p SRT feed can
/// run side by side from the same canvas.
struct ProjectStreamTarget {
    bool enabled = false;
    std::string name;
    std::string url;
    std::string key;
    /// "canvas" keeps the programme size; otherwise a fixed height with the
    /// canvas aspect ratio applied.
    int scaleHeight = 0;
    int fps = 0; ///< 0 follows the project frame rate
    int bitrateKbps = 4500;
    /// "auto", or one exact ffmpeg encoder name such as "h264_nvenc".
    std::string encoder = "auto";
    /// "h264" or "hevc". HEVC over plain RTMP is refused by the UI.
    std::string codec = "h264";
    /// Offer HEVC over RTMP through enhanced RTMP (best effort).
    bool enhancedRtmp = false;
    /// Which programme bus feeds this target.
    AudioBus audioBus = AudioBus::Master;
};

struct ProjectOutputs {
    std::string recordingDirectory;
    std::string streamUrl;
    std::string streamKey;
    int recordingBitrateKbps = 6000;
    bool recordingFragmented = false;
    std::string recordingContainer = "mp4";
    int audioBitrateKbps = 192;

    /// Fullscreen program output. -1 picks the second display automatically.
    int externalScreen = -1;
    bool externalAlwaysOnTop = false;
    bool externalHideCursor = true;

    /// Extra stream destinations. The legacy streamUrl/streamKey pair above is
    /// kept as the first target so older projects keep streaming unchanged.
    std::vector<ProjectStreamTarget> streamTargets;
};

/// One entry of the PlayList: an input shown for a fixed time with
/// its own transition.
struct PlaylistItem {
    std::string inputId;
    int durationMs = 5000;
    TransitionKind transition = TransitionKind::Fade;
    int transitionDurationMs = 500;
};

struct Playlist {
    std::string name = "Playlist";
    std::vector<PlaylistItem> items;
    bool loop = false;
    bool manual = false;
    bool clearOverlays = false;
};

/// Everything that has to survive a restart: sources, scene layouts, the
/// on-air pair, transition settings and output destinations.
struct Project {
    std::string name = "Untitled";
    int canvasWidth = 1920;
    int canvasHeight = 1080;
    int fps = 30;

    std::vector<InputDescriptor> inputs;
    std::string programId;
    std::string previewId;

    TransitionKind transitionKind = TransitionKind::Fade;
    std::uint32_t transitionDurationMs = 500;

    /// The clip used when transitionKind is Stinger.
    StingerSlot stinger;

    /// The VISCA over IP camera the PTZ panel drives. An empty address means
    /// no camera is configured, and the panel says so instead of guessing.
    PtzCamera ptz;

    /// Named values titles bind with `{{name}}`.
    std::vector<DataSource> dataSources;

    /// Always four entries after normalization, layer 1 first.
    std::vector<OverlayLayer> overlays;

    Playlist playlist;

    /// Per-input pan / routing / DSP, always normalised to one entry per input
    /// with audio after loading.
    std::vector<AudioMixState> audioMix;
    /// Master plus AUX 1–5 fader state; always six entries.
    std::array<AudioBusState, kAudioBusCount> audioBuses {};

    /// Which bus the recorder takes. Defaults to the master bus.
    AudioBus recordingBus = AudioBus::Master;

    ProjectOutputs outputs;
};

Project makeDefaultProject();

Json projectToJson(const Project& project);
Project projectFromJson(const Json& value);

bool saveProjectFile(const Project& project, const std::string& path);
bool loadProjectFile(Project& project, const std::string& path);

const InputDescriptor* findInput(const std::vector<InputDescriptor>& inputs,
    const std::string& id);

} // namespace mixvera::core