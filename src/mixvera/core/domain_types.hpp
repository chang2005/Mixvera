#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace mixvera::core {

enum class InputKind {
    Unknown,
    TestPattern,
    ScreenCapture,
    WindowCapture,
    Camera,
    Image,
    MediaFile,
    Photos,
    ImageSequence,
    VideoPlaylist,
    VideoDelay,
    Title,
    Color,
    Scene,
    DeckLink,
    Ndi,
    Stream,
    Dvd,
    PowerPoint,
    VirtualSet,
    Browser,
    Replay,
};

enum class TransitionKind {
    Cut,
    Fade,
    Wipe,
    Slide,
    Zoom,
    Fly,
    Cube,
    Stinger,
};

/// How a stinger clip's own audio is treated while the transition runs.
enum class StingerAudioMode {
    Mute,
    Clip,
};

enum class OverlayMode {
    Fullscreen,
    PictureInPicture,
};

/// One downstream overlay channel. Overlays sit above the program bus (after
/// the transition, before FTB) and survive scene changes until they are turned
/// off, following the standard downstream key model.
struct OverlayLayer {
    int layer = 1; ///< 1..4, 4 is on top
    std::string inputId;
    bool enabled = false;

    OverlayMode mode = OverlayMode::Fullscreen;
    /// Picture in picture rectangle, normalised to the canvas.
    float x = 0.62F;
    float y = 0.62F;
    float width = 0.34F;
    float height = 0.34F;
    float opacity = 1.0F;

    float panX = 0.0F;
    float panY = 0.0F;
    float zoomX = 100.0F;
    float zoomY = 100.0F;
    float rotate = 0.0F;

    int borderWidth = 0;
    int borderRadius = 0;
    std::string borderColor = "#ffffff";

    /// Auto-hide after this long; 0 keeps the overlay until it is toggled.
    int durationMs = 0;
};

/// One layer inside a scene. Geometry is normalised to the canvas (0..1) so a
/// project stays valid when the canvas resolution changes.
struct SceneItem {
    std::string inputId;
    float x = 0.0F;
    float y = 0.0F;
    float width = 1.0F;
    float height = 1.0F;
    float opacity = 1.0F;
    bool visible = true;
};

struct InputDescriptor {
    std::string id;
    std::string name;
    InputKind kind = InputKind::Unknown;
    bool active = true;

    /// Kind specific capture settings, e.g. monitor index, window handle,
    /// camera device id, file path, title text or colour value.
    std::map<std::string, std::string> params;

    /// Back to front layers; only used when kind == InputKind::Scene.
    std::vector<SceneItem> items;

    bool hasAudio = false;
    float volumeDb = 0.0F;
    bool muted = false;

    bool isScene() const { return kind == InputKind::Scene; }
};

const char* inputKindKey(InputKind kind);
InputKind inputKindFromKey(const std::string& key);
const char* inputKindLabel(InputKind kind);
bool inputKindHasAudio(InputKind kind);

const char* transitionKindKey(TransitionKind kind);
TransitionKind transitionKindFromKey(const std::string& key);
const char* transitionKindLabel(TransitionKind kind);

const char* stingerAudioModeKey(StingerAudioMode mode);
StingerAudioMode stingerAudioModeFromKey(const std::string& key);

/// One stinger clip. The transition runs the clip for its whole length and
/// switches program at `cutPointMs`, so the switch lands on the frame the
/// clip's animation covers the screen.
struct StingerSlot {
    std::string path;
    /// Where inside the clip the program switches. 0 means "half way".
    int cutPointMs = 0;
    StingerAudioMode audio = StingerAudioMode::Mute;
    /// Length of the clip. Filled in when the clip is chosen; the transition
    /// duration follows it so the whole clip plays.
    int durationMs = 1000;
};

struct TransitionState {
    TransitionKind kind = TransitionKind::Fade;
    float position = 0.0F;
    std::uint32_t durationMs = 500;
    bool active = false;
};

/// Where a named value comes from.
enum class DataSourceKind {
    /// A fixed string; useful as a manual override for a live value.
    Literal,
    /// A text file read in full, trimmed.
    File,
    /// An HTTP GET whose body is the value.
    Http,
};

const char* dataSourceKindKey(DataSourceKind kind);
DataSourceKind dataSourceKindFromKey(const std::string& key);

/// One named value a title can bind with `{{name}}`.
struct DataSource {
    /// The placeholder name, without the braces.
    std::string name = "value";
    DataSourceKind kind = DataSourceKind::Literal;
    /// The literal, a file path or an http(s) URL.
    std::string source;
    /// How often to fetch, in milliseconds. Clamped to at least 250.
    int intervalMs = 1000;
    bool enabled = true;
};

/// One VISCA over IP camera. The address is an IPv4 literal or a host name;
/// port 52381 is the VISCA-over-IP default.
struct PtzCamera {
    std::string name = "PTZ Camera";
    std::string address;
    std::uint16_t port = 52381;
    /// Pan / tilt speed in VISCA units, 1..24.
    int panSpeed = 8;
    int tiltSpeed = 8;
    /// Zoom speed, 0..7.
    int zoomSpeed = 4;
    /// Six recalled positions. An entry of -1 means the slot is empty.
    std::array<int, 6> presets {{-1, -1, -1, -1, -1, -1}};
};

struct ProgramPreviewState {
    std::string programInputId;
    std::string previewInputId;
    TransitionState transition;
};

/// One parametric EQ band as stored in the project.
struct AudioEqBandState {
    bool enabled = false;
    float frequencyHz = 1000.0F;
    float gainDb = 0.0F;
    float q = 0.7F;
};

/// Per-input processing chain, persisted with the project. The order is fixed:
/// high / low pass → four EQ bands → noise gate → compressor → pan → bus send.
struct AudioChannelDspState {
    bool enabled = false;
    /// 0 disables the filter, so an unused stage costs nothing.
    float highPassHz = 0.0F;
    float lowPassHz = 0.0F;
    std::array<AudioEqBandState, 4> bands {};

    bool gateEnabled = false;
    float gateThresholdDb = -45.0F;
    float gateRangeDb = 40.0F;

    bool compressorEnabled = false;
    float compressorThresholdDb = -18.0F;
    float compressorRatio = 3.0F;
    float compressorMakeupDb = 0.0F;
};

/// The six programme buses. Bit 0 of AudioChannelState::mixerMask feeds the
/// master bus, bits 1..5 feed AUX 1..5. Every bus is post-fader and, for the
/// AUX sends, pre master fader.
enum class AudioBus {
    Master = 0,
    Aux1,
    Aux2,
    Aux3,
    Aux4,
    Aux5,
};

constexpr int kAudioBusCount = 6;

/// Short label for a bus: "PGM", "AUX 1" … "AUX 5".
const char* audioBusName(AudioBus bus);
/// Parses "master" / "aux1" … "aux5"; an unknown key returns Master.
AudioBus audioBusFromKey(const std::string& key);
std::string audioBusKey(AudioBus bus);

/// One bus fader. An AUX send level is this gain: each AUX has its own trim,
/// independent of the master fader.
struct AudioBusState {
    float gainDb = 0.0F;
    bool muted = false;
};

struct AudioChannelState {
    std::string inputId;
    float gainDb = 0.0F;
    float pan = 0.0F;
    bool muted = false;
    std::uint32_t mixerMask = 1;
    /// Monitoring-only state: soloed channels stay audible while the rest of
    /// the mix is dimmed. Not persisted in the project file.
    bool solo = false;
    /// EQ, gate and compressor for this input.
    AudioChannelDspState dsp;
};

struct OutputState {
    std::string id;
    std::string name;
    bool running = false;
};

struct ReplayState {
    bool recording = false;
    std::uint32_t seconds = 30;
    std::uint32_t speedPercent = 100;
};

struct DeviceState {
    std::string id;
    std::string name;
    bool connected = false;
};

} // namespace mixvera::core