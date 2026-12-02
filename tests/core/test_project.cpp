#include "mixvera/core/project.hpp"

#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>

using namespace mixvera;

static void defaultProjectIsUsable()
{
    const core::Project project = core::makeDefaultProject();
    assert(!project.inputs.empty());
    assert(core::findInput(project.inputs, project.programId) != nullptr);
    assert(core::findInput(project.inputs, project.previewId) != nullptr);
    assert(project.canvasWidth >= 640);
    assert(project.fps >= 24);

    int scenes = 0;
    for (const auto& input : project.inputs) {
        if (input.isScene()) {
            ++scenes;
            assert(!input.items.empty());
        }
    }
    assert(scenes >= 2);
}

static void roundTripsThroughJson()
{
    core::Project project = core::makeDefaultProject();
    project.name = "Round Trip";
    project.canvasWidth = 1280;
    project.canvasHeight = 720;
    project.fps = 50;
    project.transitionKind = core::TransitionKind::Wipe;
    project.transitionDurationMs = 750;
    project.outputs.recordingDirectory = "D:/captures";
    project.outputs.streamUrl = "rtmp://example.test/live";
    project.outputs.streamKey = "secret";

    const std::string text = core::projectToJson(project).dump();
    const core::Project restored = core::projectFromJson(core::parseJson(text));

    assert(restored.name == project.name);
    assert(restored.canvasWidth == 1280);
    assert(restored.canvasHeight == 720);
    assert(restored.fps == 50);
    assert(restored.transitionKind == core::TransitionKind::Wipe);
    assert(restored.transitionDurationMs == 750);
    assert(restored.inputs.size() == project.inputs.size());
    assert(restored.programId == project.programId);
    assert(restored.previewId == project.previewId);
    assert(restored.outputs.streamUrl == project.outputs.streamUrl);

    for (std::size_t index = 0; index < project.inputs.size(); ++index) {
        assert(restored.inputs[index].id == project.inputs[index].id);
        assert(restored.inputs[index].kind == project.inputs[index].kind);
        assert(restored.inputs[index].params == project.inputs[index].params);
        assert(restored.inputs[index].items.size() == project.inputs[index].items.size());
    }
}

static void savesAndLoadsFromDisk()
{
    const auto path = std::filesystem::temp_directory_path() / "mixvera-project-test.json";
    core::Project project = core::makeDefaultProject();
    project.name = "Disk";
    assert(core::saveProjectFile(project, path.string()));

    core::Project loaded;
    assert(core::loadProjectFile(loaded, path.string()));
    assert(loaded.name == "Disk");
    assert(loaded.inputs.size() == project.inputs.size());

    std::filesystem::remove(path);
}

static void kindKeysRoundTrip()
{
    for (auto kind : {core::InputKind::ScreenCapture, core::InputKind::WindowCapture,
             core::InputKind::Camera, core::InputKind::Image, core::InputKind::MediaFile,
             core::InputKind::Photos, core::InputKind::ImageSequence,
             core::InputKind::VideoPlaylist, core::InputKind::VideoDelay,
             core::InputKind::Title, core::InputKind::Color, core::InputKind::Scene,
             core::InputKind::TestPattern}) {
        const std::string key = core::inputKindKey(kind);
        assert(core::inputKindFromKey(key) == kind);
    }
    assert(core::inputKindFromKey("nonsense") == core::InputKind::Unknown);

    for (auto kind : {core::TransitionKind::Cut, core::TransitionKind::Fade,
             core::TransitionKind::Wipe, core::TransitionKind::Slide,
             core::TransitionKind::Zoom, core::TransitionKind::Fly,
             core::TransitionKind::Cube}) {
        assert(core::transitionKindFromKey(core::transitionKindKey(kind)) == kind);
    }
    assert(core::transitionKindKey(core::TransitionKind::Fly) == "fly");
    assert(core::transitionKindKey(core::TransitionKind::Cube) == "cube");
}

static void overlayLayersRoundTrip()
{
    core::Project project = core::makeDefaultProject();
    assert(project.overlays.size() == 4);
    for (int index = 0; index < 4; ++index) {
        assert(project.overlays[static_cast<std::size_t>(index)].layer == index + 1);
        assert(!project.overlays[static_cast<std::size_t>(index)].enabled);
    }

    project.overlays[0].inputId = "title-1";
    project.overlays[0].enabled = true;
    project.overlays[0].mode = core::OverlayMode::PictureInPicture;
    project.overlays[0].x = 0.1F;
    project.overlays[0].y = 0.2F;
    project.overlays[0].width = 0.4F;
    project.overlays[0].height = 0.3F;
    project.overlays[0].opacity = 0.75F;
    project.overlays[0].panX = 5.0F;
    project.overlays[0].panY = -6.0F;
    project.overlays[0].zoomX = 120.0F;
    project.overlays[0].zoomY = 110.0F;
    project.overlays[0].rotate = 15.0F;
    project.overlays[0].borderWidth = 8;
    project.overlays[0].borderRadius = 16;
    project.overlays[0].borderColor = "#00ff00";
    project.overlays[0].durationMs = 5000;
    project.overlays[2].inputId = "missing-input";
    project.overlays[2].enabled = true;

    const core::Project restored = core::projectFromJson(core::parseJson(
        core::projectToJson(project).dump()));
    assert(restored.overlays.size() == 4);
    assert(restored.overlays[0].layer == 1);
    assert(restored.overlays[0].inputId == "title-1");
    assert(restored.overlays[0].enabled);
    assert(restored.overlays[0].mode == core::OverlayMode::PictureInPicture);
    assert(restored.overlays[0].x > 0.09F && restored.overlays[0].x < 0.11F);
    assert(restored.overlays[0].y > 0.19F && restored.overlays[0].y < 0.21F);
    assert(restored.overlays[0].width > 0.39F && restored.overlays[0].width < 0.41F);
    assert(restored.overlays[0].height > 0.29F && restored.overlays[0].height < 0.31F);
    assert(restored.overlays[0].opacity > 0.74F && restored.overlays[0].opacity < 0.76F);
    assert(restored.overlays[0].panX == 5.0F);
    assert(restored.overlays[0].panY == -6.0F);
    assert(restored.overlays[0].zoomX == 120.0F);
    assert(restored.overlays[0].zoomY == 110.0F);
    assert(restored.overlays[0].rotate == 15.0F);
    assert(restored.overlays[0].borderWidth == 8);
    assert(restored.overlays[0].borderRadius == 16);
    assert(restored.overlays[0].borderColor == "#00ff00");
    assert(restored.overlays[0].durationMs == 5000);
    assert(restored.overlays[2].layer == 3);
    // Unknown ids cannot be composited, so loading must clear them.
    assert(restored.overlays[2].inputId.empty());
    assert(!restored.overlays[2].enabled);
    assert(!restored.overlays[1].enabled);
}

static void sceneLayerGeometrySurvives()
{
    core::Project project = core::makeDefaultProject();
    for (auto& input : project.inputs) {
        if (!input.isScene()) {
            continue;
        }
        input.items.front().x = 0.25F;
        input.items.front().width = 0.5F;
    }
    const core::Project restored = core::projectFromJson(core::parseJson(
        core::projectToJson(project).dump()));

    for (const auto& input : restored.inputs) {
        if (!input.isScene()) {
            continue;
        }
        assert(input.items.front().x > 0.24F && input.items.front().x < 0.26F);
        assert(input.items.front().width > 0.49F && input.items.front().width < 0.51F);
    }
}

static void playlistAndOutputOptionsRoundTrip()
{
    core::Project project = core::makeDefaultProject();
    project.playlist.loop = true;
    project.playlist.manual = true;
    project.playlist.clearOverlays = true;
    project.playlist.items.push_back({"camera-1", 4000, core::TransitionKind::Fade, 600});
    project.playlist.items.push_back({"scene-2", 7000, core::TransitionKind::Cut, 0});
    project.playlist.items.push_back({"missing-input", 3000, core::TransitionKind::Wipe, 400});
    project.outputs.recordingBitrateKbps = 8500;
    project.outputs.recordingFragmented = true;
    project.outputs.recordingContainer = "mkv";
    project.outputs.externalScreen = 1;
    project.outputs.externalAlwaysOnTop = true;
    project.outputs.externalHideCursor = false;

    const core::Project restored = core::projectFromJson(core::parseJson(
        core::projectToJson(project).dump()));
    assert(restored.playlist.loop);
    assert(restored.playlist.manual);
    assert(restored.playlist.clearOverlays);
    // Unknown inputs cannot be played, so loading drops them.
    assert(restored.playlist.items.size() == 2);
    assert(restored.playlist.items[0].inputId == "camera-1");
    assert(restored.playlist.items[0].durationMs == 4000);
    assert(restored.playlist.items[0].transition == core::TransitionKind::Fade);
    assert(restored.playlist.items[1].inputId == "scene-2");
    assert(restored.playlist.items[1].transition == core::TransitionKind::Cut);
    assert(restored.outputs.recordingBitrateKbps == 8500);
    assert(restored.outputs.recordingFragmented);
    assert(restored.outputs.recordingContainer == "mkv");
    assert(restored.outputs.externalScreen == 1);
    assert(restored.outputs.externalAlwaysOnTop);
    assert(!restored.outputs.externalHideCursor);
}

int main()
{
    defaultProjectIsUsable();
    roundTripsThroughJson();
    savesAndLoadsFromDisk();
    kindKeysRoundTrip();
    overlayLayersRoundTrip();
    sceneLayerGeometrySurvives();
    playlistAndOutputOptionsRoundTrip();
    std::cout << "project tests passed\n";
    return 0;
}