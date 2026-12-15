#pragma once

#include "mixvera/core/domain_types.hpp"
#include "mixvera/core/json_document.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace mixvera::core {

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

    /// Always four entries after normalization, layer 1 first.
    std::vector<OverlayLayer> overlays;

    Playlist playlist;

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