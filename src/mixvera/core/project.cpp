#include "mixvera/core/project.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace mixvera::core {

namespace {

Json sceneItemToJson(const SceneItem& item)
{
    return Json{{"input", item.inputId}, {"x", item.x}, {"y", item.y},
        {"width", item.width}, {"height", item.height},
        {"opacity", item.opacity}, {"visible", item.visible}};
}

SceneItem sceneItemFromJson(const Json& value)
{
    SceneItem item;
    item.inputId = value.value("input", std::string());
    item.x = value.value("x", 0.0F);
    item.y = value.value("y", 0.0F);
    item.width = value.value("width", 1.0F);
    item.height = value.value("height", 1.0F);
    item.opacity = value.value("opacity", 1.0F);
    item.visible = value.value("visible", true);
    return item;
}

std::vector<OverlayLayer> normalizedOverlays(const std::vector<OverlayLayer>& source)
{
    std::vector<OverlayLayer> result(4);
    for (int index = 0; index < 4; ++index) {
        result[index].layer = index + 1;
    }
    for (const auto& overlay : source) {
        if (overlay.layer < 1 || overlay.layer > 4) {
            continue;
        }
        auto& target = result[overlay.layer - 1];
        target.inputId = overlay.inputId;
        target.enabled = overlay.enabled && !overlay.inputId.empty();
        target.mode = overlay.mode;
        target.x = std::clamp(overlay.x, 0.0F, 1.0F);
        target.y = std::clamp(overlay.y, 0.0F, 1.0F);
        target.width = std::clamp(overlay.width, 0.01F, 1.0F);
        target.height = std::clamp(overlay.height, 0.01F, 1.0F);
        target.opacity = std::clamp(overlay.opacity, 0.0F, 1.0F);
        target.panX = overlay.panX;
        target.panY = overlay.panY;
        target.zoomX = std::clamp(overlay.zoomX, 10.0F, 400.0F);
        target.zoomY = std::clamp(overlay.zoomY, 10.0F, 400.0F);
        target.rotate = std::clamp(overlay.rotate, -180.0F, 180.0F);
        target.borderWidth = std::clamp(overlay.borderWidth, 0, 200);
        target.borderRadius = std::clamp(overlay.borderRadius, 0, 400);
        target.borderColor = overlay.borderColor;
        target.durationMs = std::clamp(overlay.durationMs, 0, 86400000);
    }
    return result;
}

Json inputToJson(const InputDescriptor& input)
{
    Json params = Json::object();
    for (const auto& [key, value] : input.params) {
        params[key] = value;
    }

    Json items = Json::array();
    for (const auto& item : input.items) {
        items.push_back(sceneItemToJson(item));
    }

    return Json{{"id", input.id}, {"name", input.name},
        {"kind", inputKindKey(input.kind)}, {"active", input.active},
        {"params", params}, {"items", items},
        {"hasAudio", input.hasAudio}, {"volumeDb", input.volumeDb},
        {"muted", input.muted}};
}

InputDescriptor inputFromJson(const Json& value)
{
    InputDescriptor input;
    input.id = value.value("id", std::string());
    input.name = value.value("name", std::string());
    input.kind = inputKindFromKey(value.value("kind", std::string("unknown")));
    input.active = value.value("active", true);
    if (value.contains("params") && value["params"].is_object()) {
        for (auto it = value["params"].begin(); it != value["params"].end(); ++it) {
            input.params[it.key()] = it.value().is_string() ? it.value().get<std::string>()
                                                            : it.value().dump();
        }
    }
    if (value.contains("items") && value["items"].is_array()) {
        for (const auto& item : value["items"]) {
            input.items.push_back(sceneItemFromJson(item));
        }
    }
    input.hasAudio = value.value("hasAudio", inputKindHasAudio(input.kind));
    input.volumeDb = value.value("volumeDb", 0.0F);
    input.muted = value.value("muted", false);
    return input;
}

InputDescriptor makeScene(const std::string& id, const std::string& name)
{
    InputDescriptor scene;
    scene.id = id;
    scene.name = name;
    scene.kind = InputKind::Scene;
    return scene;
}

Json playlistToJson(const Playlist& playlist)
{
    Json items = Json::array();
    for (const auto& item : playlist.items) {
        items.push_back(Json{{"input", item.inputId},
            {"durationMs", item.durationMs},
            {"transition", transitionKindKey(item.transition)},
            {"transitionDurationMs", item.transitionDurationMs}});
    }
    return Json{{"name", playlist.name}, {"items", items}, {"loop", playlist.loop},
        {"manual", playlist.manual}, {"clearOverlays", playlist.clearOverlays}};
}

Json streamTargetToJson(const ProjectStreamTarget& target)
{
    return Json{{"enabled", target.enabled},
        {"name", target.name},
        {"url", target.url},
        {"key", target.key},
        {"scaleHeight", target.scaleHeight},
        {"fps", target.fps},
        {"bitrateKbps", target.bitrateKbps},
        {"encoder", target.encoder},
        {"codec", target.codec},
        {"enhancedRtmp", target.enhancedRtmp},
        {"audioBus", audioBusKey(target.audioBus)}};
}

ProjectStreamTarget streamTargetFromJson(const Json& value)
{
    ProjectStreamTarget target;
    target.enabled = value.value("enabled", false);
    target.name = value.value("name", std::string());
    target.url = value.value("url", std::string());
    target.key = value.value("key", std::string());
    target.scaleHeight = std::clamp(value.value("scaleHeight", 0), 0, 4320);
    target.fps = std::clamp(value.value("fps", 0), 0, 120);
    target.bitrateKbps = std::clamp(value.value("bitrateKbps", 4500), 200, 100000);
    target.encoder = value.value("encoder", std::string("auto"));
    const std::string codec = value.value("codec", std::string("h264"));
    target.codec = codec == "hevc" ? "hevc" : "h264";
    target.enhancedRtmp = value.value("enhancedRtmp", false);
    target.audioBus = audioBusFromKey(value.value("audioBus", std::string("master")));
    return target;
}

Json dspToJson(const AudioChannelDspState& dsp)
{
    Json bands = Json::array();
    for (const auto& band : dsp.bands) {
        bands.push_back(Json{{"on", band.enabled}, {"hz", band.frequencyHz},
            {"gainDb", band.gainDb}, {"q", band.q}});
    }
    return Json{{"enabled", dsp.enabled},
        {"highPassHz", dsp.highPassHz},
        {"lowPassHz", dsp.lowPassHz},
        {"bands", bands},
        {"gate", Json{{"enabled", dsp.gateEnabled},
                     {"thresholdDb", dsp.gateThresholdDb},
                     {"rangeDb", dsp.gateRangeDb}}},
        {"compressor", Json{{"enabled", dsp.compressorEnabled},
                            {"thresholdDb", dsp.compressorThresholdDb},
                            {"ratio", dsp.compressorRatio},
                            {"makeupDb", dsp.compressorMakeupDb}}}};
}

AudioChannelDspState dspFromJson(const Json& value)
{
    AudioChannelDspState dsp;
    if (!value.is_object()) {
        return dsp;
    }
    dsp.enabled = value.value("enabled", false);
    dsp.highPassHz = std::clamp(value.value("highPassHz", 0.0F), 0.0F, 2000.0F);
    dsp.lowPassHz = std::clamp(value.value("lowPassHz", 0.0F), 0.0F, 24000.0F);
    if (value.contains("bands") && value["bands"].is_array()) {
        size_t index = 0;
        for (const auto& entry : value["bands"]) {
            if (index >= dsp.bands.size()) {
                break;
            }
            if (entry.is_object()) {
                auto& band = dsp.bands[index];
                band.enabled = entry.value("on", false);
                band.frequencyHz = std::clamp(entry.value("hz", 1000.0F), 20.0F, 20000.0F);
                band.gainDb = std::clamp(entry.value("gainDb", 0.0F), -18.0F, 18.0F);
                band.q = std::clamp(entry.value("q", 0.7F), 0.2F, 8.0F);
            }
            ++index;
        }
    }
    if (value.contains("gate") && value["gate"].is_object()) {
        const auto& gate = value["gate"];
        dsp.gateEnabled = gate.value("enabled", false);
        dsp.gateThresholdDb = std::clamp(gate.value("thresholdDb", -45.0F), -80.0F, 0.0F);
        dsp.gateRangeDb = std::clamp(gate.value("rangeDb", 40.0F), 0.0F, 80.0F);
    }
    if (value.contains("compressor") && value["compressor"].is_object()) {
        const auto& compressor = value["compressor"];
        dsp.compressorEnabled = compressor.value("enabled", false);
        dsp.compressorThresholdDb = std::clamp(
            compressor.value("thresholdDb", -18.0F), -60.0F, 0.0F);
        dsp.compressorRatio = std::clamp(compressor.value("ratio", 3.0F), 1.0F, 20.0F);
        dsp.compressorMakeupDb = std::clamp(
            compressor.value("makeupDb", 0.0F), 0.0F, 24.0F);
    }
    return dsp;
}

Playlist playlistFromJson(const Json& value)
{
    Playlist playlist;
    if (!value.is_object()) {
        return playlist;
    }
    playlist.name = value.value("name", std::string("Playlist"));
    playlist.loop = value.value("loop", false);
    playlist.manual = value.value("manual", false);
    playlist.clearOverlays = value.value("clearOverlays", false);
    if (value.contains("items") && value["items"].is_array()) {
        for (const auto& entry : value["items"]) {
            if (!entry.is_object()) {
                continue;
            }
            PlaylistItem item;
            item.inputId = entry.value("input", std::string());
            if (item.inputId.empty()) {
                continue;
            }
            item.durationMs = std::clamp(entry.value("durationMs", 5000), 500, 86400000);
            item.transition = transitionKindFromKey(
                entry.value("transition", std::string("fade")));
            item.transitionDurationMs = std::clamp(
                entry.value("transitionDurationMs", 500), 0, 60000);
            playlist.items.push_back(item);
        }
    }
    return playlist;
}

} // namespace

const InputDescriptor* findInput(const std::vector<InputDescriptor>& inputs,
    const std::string& id)
{
    const auto it = std::find_if(inputs.begin(), inputs.end(),
        [&](const auto& input) { return input.id == id; });
    return it == inputs.end() ? nullptr : &*it;
}

Project makeDefaultProject()
{
    Project project;
    project.name = "Welcome";
    project.outputs.recordingDirectory = "recordings";
    project.transitionKind = TransitionKind::Fade;
    project.transitionDurationMs = 500;

    InputDescriptor pattern;
    pattern.id = "camera-1";
    pattern.name = "Camera 1";
    pattern.kind = InputKind::TestPattern;
    pattern.params["pattern"] = "bars";
    // The welcome inputs stand in for cameras, so they carry audio and give
    // the mixer real strips instead of an empty dock on first launch.
    pattern.hasAudio = true;

    InputDescriptor colour;
    colour.id = "camera-2";
    colour.name = "Camera 2";
    colour.kind = InputKind::Color;
    colour.params["color"] = "#2743a6";
    colour.hasAudio = true;
    colour.volumeDb = -6.0F;

    InputDescriptor title;
    title.id = "title-1";
    title.name = "Mixvera Title";
    title.kind = InputKind::Title;
    title.params["text"] = "MIXVERA\nLIVE PRODUCTION";
    title.params["color"] = "#ffffff";
    title.params["size"] = "64";
    title.params["align"] = "center";

    InputDescriptor sceneOne = makeScene("scene-1", "Scene 1");
    sceneOne.items.push_back({"camera-1", 0.0F, 0.0F, 1.0F, 1.0F, 1.0F, true});
    sceneOne.items.push_back({"title-1", 0.06F, 0.70F, 0.70F, 0.22F, 1.0F, true});

    InputDescriptor sceneTwo = makeScene("scene-2", "Scene 2");
    sceneTwo.items.push_back({"camera-2", 0.0F, 0.0F, 1.0F, 1.0F, 1.0F, true});
    sceneTwo.items.push_back({"title-1", 0.06F, 0.70F, 0.70F, 0.22F, 0.65F, true});

    project.inputs = {pattern, colour, title, sceneOne, sceneTwo};
    project.programId = "scene-1";
    project.previewId = "scene-2";
    project.overlays = normalizedOverlays({});
    for (const auto& input : project.inputs) {
        if (input.hasAudio) {
            AudioMixState mix;
            mix.inputId = input.id;
            project.audioMix.push_back(mix);
        }
    }
    return project;
}

Json projectToJson(const Project& project)
{
    Json inputs = Json::array();
    for (const auto& input : project.inputs) {
        inputs.push_back(inputToJson(input));
    }

    Json audioMix = Json::array();
    for (const auto& mix : project.audioMix) {
        audioMix.push_back(Json{{"input", mix.inputId},
            {"pan", mix.pan}, {"mask", mix.mixerMask}, {"dsp", dspToJson(mix.dsp)}});
    }

    Json audioBuses = Json::array();
    for (size_t index = 1; index < project.audioBuses.size(); ++index) {
        audioBuses.push_back(Json{{"bus", audioBusKey(static_cast<AudioBus>(index))},
            {"gainDb", project.audioBuses[index].gainDb},
            {"muted", project.audioBuses[index].muted}});
    }

    Json overlays = Json::array();
    for (const auto& overlay : normalizedOverlays(project.overlays)) {
        overlays.push_back(Json{{"layer", overlay.layer},
            {"input", overlay.inputId}, {"enabled", overlay.enabled},
            {"mode", overlay.mode == OverlayMode::PictureInPicture ? "pip" : "full"},
            {"x", overlay.x}, {"y", overlay.y}, {"width", overlay.width},
            {"height", overlay.height}, {"opacity", overlay.opacity},
            {"panX", overlay.panX}, {"panY", overlay.panY},
            {"zoomX", overlay.zoomX}, {"zoomY", overlay.zoomY},
            {"rotate", overlay.rotate}, {"borderWidth", overlay.borderWidth},
            {"borderRadius", overlay.borderRadius},
            {"borderColor", overlay.borderColor},
            {"durationMs", overlay.durationMs}});
    }

    return Json{{"schema", "mixvera.project"}, {"version", 1},
        {"name", project.name},
        {"canvas", Json{{"width", project.canvasWidth}, {"height", project.canvasHeight},
                        {"fps", project.fps}}},
        {"inputs", inputs},
        {"program", project.programId},
        {"preview", project.previewId},
        {"transition",
            Json{{"kind", transitionKindKey(project.transitionKind)},
                {"durationMs", project.transitionDurationMs}}},
        {"stinger",
            Json{{"path", project.stinger.path},
                {"cutPointMs", project.stinger.cutPointMs},
                {"audio", stingerAudioModeKey(project.stinger.audio)},
                {"durationMs", project.stinger.durationMs}}},
        {"ptz",
            Json{{"name", project.ptz.name},
                {"address", project.ptz.address},
                {"port", project.ptz.port},
                {"panSpeed", project.ptz.panSpeed},
                {"tiltSpeed", project.ptz.tiltSpeed},
                {"zoomSpeed", project.ptz.zoomSpeed},
                {"presets", [&] {
                     Json list = Json::array();
                     for (int preset : project.ptz.presets) {
                         list.push_back(preset);
                     }
                     return list;
                 }()}}},
        {"dataSources", [&] {
             Json list = Json::array();
             for (const auto& source : project.dataSources) {
                 list.push_back(Json{{"name", source.name},
                     {"kind", dataSourceKindKey(source.kind)},
                     {"source", source.source},
                     {"intervalMs", source.intervalMs},
                     {"enabled", source.enabled}});
             }
             return list;
         }()},
        {"overlays", overlays},
        {"playlist", playlistToJson(project.playlist)},
        {"audioMix", audioMix},
        {"audioBuses", audioBuses},
        {"recordingBus", audioBusKey(project.recordingBus)},
        {"outputs",
            Json{{"recordingDirectory", project.outputs.recordingDirectory},
                {"streamUrl", project.outputs.streamUrl},
                {"streamKey", project.outputs.streamKey},
                {"recordingBitrateKbps", project.outputs.recordingBitrateKbps},
                {"recordingFragmented", project.outputs.recordingFragmented},
                {"recordingContainer", project.outputs.recordingContainer},
                {"audioBitrateKbps", project.outputs.audioBitrateKbps},
                {"externalScreen", project.outputs.externalScreen},
                {"externalAlwaysOnTop", project.outputs.externalAlwaysOnTop},
                {"externalHideCursor", project.outputs.externalHideCursor},
                {"streamTargets", [&] {
                     Json list = Json::array();
                     for (const auto& target : project.outputs.streamTargets) {
                         list.push_back(streamTargetToJson(target));
                     }
                     return list;
                 }()}}}};
}

Project projectFromJson(const Json& value)
{
    Project project;
    project.name = value.value("name", std::string("Untitled"));

    if (value.contains("canvas") && value["canvas"].is_object()) {
        const auto& canvas = value["canvas"];
        project.canvasWidth = std::clamp(canvas.value("width", 1920), 320, 7680);
        project.canvasHeight = std::clamp(canvas.value("height", 1080), 180, 4320);
        project.fps = std::clamp(canvas.value("fps", 30), 1, 120);
    }

    if (value.contains("inputs") && value["inputs"].is_array()) {
        for (const auto& entry : value["inputs"]) {
            project.inputs.push_back(inputFromJson(entry));
        }
    }

    project.programId = value.value("program", std::string());
    project.previewId = value.value("preview", std::string());

    if (value.contains("transition") && value["transition"].is_object()) {
        const auto& transition = value["transition"];
        project.transitionKind = transitionKindFromKey(
            transition.value("kind", std::string("fade")));
        project.transitionDurationMs = transition.value("durationMs", 500U);
    }

    if (value.contains("stinger") && value["stinger"].is_object()) {
        const auto& stinger = value["stinger"];
        project.stinger.path = stinger.value("path", std::string());
        project.stinger.cutPointMs = std::clamp(
            stinger.value("cutPointMs", 0), 0, 60000);
        project.stinger.audio = stingerAudioModeFromKey(
            stinger.value("audio", std::string("mute")));
        project.stinger.durationMs = std::clamp(
            stinger.value("durationMs", 1000), 0, 60000);
    }

    if (value.contains("ptz") && value["ptz"].is_object()) {
        const auto& ptz = value["ptz"];
        project.ptz.name = ptz.value("name", std::string("PTZ Camera"));
        project.ptz.address = ptz.value("address", std::string());
        project.ptz.port = static_cast<std::uint16_t>(
            std::clamp(ptz.value("port", 52381), 1, 65535));
        project.ptz.panSpeed = std::clamp(ptz.value("panSpeed", 8), 1, 24);
        project.ptz.tiltSpeed = std::clamp(ptz.value("tiltSpeed", 8), 1, 24);
        project.ptz.zoomSpeed = std::clamp(ptz.value("zoomSpeed", 4), 0, 7);
        if (ptz.contains("presets") && ptz["presets"].is_array()) {
            for (std::size_t index = 0; index < project.ptz.presets.size()
                && index < ptz["presets"].size(); ++index) {
                const int preset = ptz["presets"][index].get<int>();
                project.ptz.presets[index] = (preset >= 0 && preset <= 127) ? preset : -1;
            }
        }
    }

    if (value.contains("dataSources") && value["dataSources"].is_array()) {
        for (const auto& entry : value["dataSources"]) {
            if (!entry.is_object()) {
                continue;
            }
            DataSource source;
            source.name = entry.value("name", std::string("value"));
            source.kind = dataSourceKindFromKey(
                entry.value("kind", std::string("literal")));
            source.source = entry.value("source", std::string());
            source.intervalMs = std::clamp(entry.value("intervalMs", 1000), 250, 3600000);
            source.enabled = entry.value("enabled", true);
            if (!source.name.empty()) {
                project.dataSources.push_back(source);
            }
        }
    }

    if (value.contains("overlays") && value["overlays"].is_array()) {
        std::vector<OverlayLayer> overlays;
        for (const auto& entry : value["overlays"]) {
            if (!entry.is_object()) {
                continue;
            }
            OverlayLayer overlay;
            overlay.layer = entry.value("layer", 0);
            overlay.inputId = entry.value("input", std::string());
            overlay.enabled = entry.value("enabled", false);
            overlay.mode = entry.value("mode", std::string("full")) == "pip"
                ? OverlayMode::PictureInPicture
                : OverlayMode::Fullscreen;
            overlay.x = entry.value("x", 0.62F);
            overlay.y = entry.value("y", 0.62F);
            overlay.width = entry.value("width", 0.34F);
            overlay.height = entry.value("height", 0.34F);
            overlay.opacity = entry.value("opacity", 1.0F);
            overlay.panX = entry.value("panX", 0.0F);
            overlay.panY = entry.value("panY", 0.0F);
            overlay.zoomX = entry.value("zoomX", 100.0F);
            overlay.zoomY = entry.value("zoomY", 100.0F);
            overlay.rotate = entry.value("rotate", 0.0F);
            overlay.borderWidth = entry.value("borderWidth", 0);
            overlay.borderRadius = entry.value("borderRadius", 0);
            overlay.borderColor = entry.value("borderColor", std::string("#ffffff"));
            overlay.durationMs = entry.value("durationMs", 0);
            overlays.push_back(overlay);
        }
        project.overlays = normalizedOverlays(overlays);
    } else {
        project.overlays = normalizedOverlays({});
    }

    if (value.contains("playlist") && value["playlist"].is_object()) {
        project.playlist = playlistFromJson(value["playlist"]);
    }

    if (value.contains("audioMix") && value["audioMix"].is_array()) {
        for (const auto& entry : value["audioMix"]) {
            if (!entry.is_object()) {
                continue;
            }
            AudioMixState mix;
            mix.inputId = entry.value("input", std::string());
            if (mix.inputId.empty()) {
                continue;
            }
            mix.pan = std::clamp(entry.value("pan", 0.0F), -1.0F, 1.0F);
            mix.mixerMask = entry.value("mask", 1U) & 0x3F;
            if (mix.mixerMask == 0) {
                // A mask of zero would make the input inaudible everywhere with
                // no visible cause, so fall back to the master bus.
                mix.mixerMask = 1;
            }
            if (entry.contains("dsp")) {
                mix.dsp = dspFromJson(entry["dsp"]);
            }
            project.audioMix.push_back(mix);
        }
    }

    if (value.contains("audioBuses") && value["audioBuses"].is_array()) {
        for (const auto& entry : value["audioBuses"]) {
            if (!entry.is_object()) {
                continue;
            }
            const auto bus = audioBusFromKey(entry.value("bus", std::string()));
            const auto index = static_cast<size_t>(bus);
            if (index == 0 || index >= project.audioBuses.size()) {
                continue;
            }
            project.audioBuses[index].gainDb = std::clamp(
                entry.value("gainDb", 0.0F), -60.0F, 12.0F);
            project.audioBuses[index].muted = entry.value("muted", false);
        }
    }

    project.recordingBus = audioBusFromKey(
        value.value("recordingBus", std::string("master")));

    if (value.contains("outputs") && value["outputs"].is_object()) {
        const auto& outputs = value["outputs"];
        project.outputs.recordingDirectory = outputs.value(
            "recordingDirectory", std::string("recordings"));
        project.outputs.streamUrl = outputs.value("streamUrl", std::string());
        project.outputs.streamKey = outputs.value("streamKey", std::string());
        project.outputs.recordingBitrateKbps = std::clamp(
            outputs.value("recordingBitrateKbps", 6000), 500, 100000);
        project.outputs.recordingFragmented = outputs.value("recordingFragmented", false);
        const std::string container = outputs.value(
            "recordingContainer", std::string("mp4"));
        project.outputs.recordingContainer = container == "mkv" ? "mkv" : "mp4";
        project.outputs.audioBitrateKbps = std::clamp(
            outputs.value("audioBitrateKbps", 192), 32, 512);
        project.outputs.externalScreen = std::clamp(
            outputs.value("externalScreen", -1), -1, 16);
        project.outputs.externalAlwaysOnTop = outputs.value("externalAlwaysOnTop", false);
        project.outputs.externalHideCursor = outputs.value("externalHideCursor", true);

        project.outputs.streamTargets.clear();
        if (outputs.contains("streamTargets") && outputs["streamTargets"].is_array()) {
            for (const auto& entry : outputs["streamTargets"]) {
                if (!entry.is_object()) {
                    continue;
                }
                project.outputs.streamTargets.push_back(streamTargetFromJson(entry));
            }
        }
        // Older projects only carry the single legacy pair; promote it so the
        // multi-target path sees one destination instead of none.
        if (project.outputs.streamTargets.empty()
            && (!project.outputs.streamUrl.empty() || !project.outputs.streamKey.empty())) {
            ProjectStreamTarget legacy;
            legacy.enabled = true;
            legacy.name = "Stream 1";
            legacy.url = project.outputs.streamUrl;
            legacy.key = project.outputs.streamKey;
            project.outputs.streamTargets.push_back(legacy);
        }
    }

    if (project.inputs.empty()) {
        return makeDefaultProject();
    }

    const InputDescriptor* program = findInput(project.inputs, project.programId);
    if (!program) {
        project.programId = project.inputs.front().id;
    }
    const InputDescriptor* preview = findInput(project.inputs, project.previewId);
    if (!preview) {
        project.previewId = project.inputs.size() > 1 ? project.inputs[1].id
                                                      : project.programId;
    }
    for (auto& overlay : project.overlays) {
        if (!overlay.inputId.empty() && !findInput(project.inputs, overlay.inputId)) {
            overlay.inputId.clear();
            overlay.enabled = false;
        }
    }
    // One mix entry per audio input, in input order, so the mixer always has a
    // channel to show and a removed input never leaves a stale entry behind.
    std::vector<AudioMixState> normalizedMix;
    for (const auto& input : project.inputs) {
        if (!input.hasAudio) {
            continue;
        }
        AudioMixState mix;
        mix.inputId = input.id;
        for (const auto& candidate : project.audioMix) {
            if (candidate.inputId == input.id) {
                mix = candidate;
                break;
            }
        }
        normalizedMix.push_back(mix);
    }
    project.audioMix = std::move(normalizedMix);
    project.playlist.items.erase(std::remove_if(project.playlist.items.begin(),
                                    project.playlist.items.end(),
                                    [&](const PlaylistItem& item) {
                                        return !findInput(project.inputs, item.inputId);
                                    }),
        project.playlist.items.end());
    return project;
}

bool saveProjectFile(const Project& project, const std::string& path)
{
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    if (!stream) {
        return false;
    }
    stream << projectToJson(project).dump(2);
    return static_cast<bool>(stream);
}

bool loadProjectFile(Project& project, const std::string& path)
{
    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        return false;
    }
    std::ostringstream buffer;
    buffer << stream.rdbuf();
    try {
        project = projectFromJson(parseJson(buffer.str()));
    } catch (const std::exception&) {
        return false;
    }
    return true;
}

} // namespace mixvera::core