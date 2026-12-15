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
    return project;
}

Json projectToJson(const Project& project)
{
    Json inputs = Json::array();
    for (const auto& input : project.inputs) {
        inputs.push_back(inputToJson(input));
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
        {"overlays", overlays},
        {"playlist", playlistToJson(project.playlist)},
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
                {"externalHideCursor", project.outputs.externalHideCursor}}}};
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