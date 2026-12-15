# Mixvera

[简体中文](README.md) ｜ **English**

Mixvera is an open-source live production switcher. `0.9.1` ships a dual-monitor director workspace, 21 input kinds, scene compositing, ten transitions (including a Stinger video transition), four downstream overlay layers, chroma keying over the whole frame, a rectangle or a polygon, seven title styles (GT title packages render their `Effect` blur / shadow / glow / skew subtree), **48 kHz six-bus audio (PGM + AUX 1–5) with a per-input EQ / gate / compressor / pan chain**, PTZ camera control over VISCA-over-IP, on-screen annotation, named data sources, MultiCorder, hardware encoders and multi-destination streaming, plus a web controller, tally lights, scripting, activators and alerts. The interface and every string are available in Simplified Chinese and English.

![Mixvera 0.9.1 workspace: program / preview, the transition column with Stinger, and a mixer with live levels](docs/demo/mixvera-0.9-mixer-en.png)

![Mixvera 0.9.1 Settings → Audio DSP: the processing chain, gate / compressor and the A–F bus notes](docs/demo/mixvera-0.9.1-settings-dsp-en.png)

![Mixvera 0.9.1 Settings → PTZ: VISCA over IP and the preset positions](docs/demo/mixvera-0.9.1-settings-ptz-en.png)

![Mixvera 0.9.1 Settings → Audio Output: master gain, mute and the record-audio switch](docs/demo/mixvera-0.9-settings-audio-en.png)

![Mixvera 0.8 Input Select: stream / SRT input and the keying page](docs/demo/mixvera-0.8-input-stream-en.png)

![Mixvera 0.8 Input Select: web browser / video call / Zoom](docs/demo/mixvera-0.8-input-browser-en.png)

![Mixvera 0.8 Settings → Web Controller: port, LAN and token](docs/demo/mixvera-0.8-settings-web-en.png)

## Feature overview

### Inputs (all 21 kinds usable)

| Category | Implementation |
| --- | --- |
| Video / Image / Photos / Image Sequence / Video Playlist / Video Delay | ffmpeg and Qt Multimedia playback with looping, shuffle, slide interval and a delay queue |
| Camera | Qt Multimedia capture, with the capture device's audio streamed into the mix |
| Screen / Window capture | Win32 desktop and window grabbing |
| DVD | ffmpeg `dvdvideo` over ISO / VIDEO_TS |
| NDI | NDI 5/6 runtime loaded dynamically; source discovery and receive, BGRA / BGRX / UYVY |
| Stream / SRT | RTSP / SRT / RTMP / UDP / HTTP pull with decode frame rate, reconnect and hardware acceleration |
| Instant Replay | Process-wide JPEG ring buffer, 10 fps, up to 30 s, 960×540 |
| PowerPoint | Slides exported to PNG through PowerShell COM and rotated on an interval |
| Virtual Set | Camera + internal keying + background image + presenter scaling |
| Web Browser / Video Call / Zoom | Edge `--app` window captured through Win32 `PrintWindow` |
| Title | Seven styles: full screen / lower third / countdown / scoreboard / caption bar / ticker / title package |
| Colour / Test Pattern | Slates and signal checks |

- **Keying**: any capture, image or video input can enable a blue / green chroma key (similarity, smoothness, spill suppression) or any custom colour, applied to the **whole frame, a rectangle or a polygon**; pixels outside the region stay byte-identical
- **Input effects**: pan, zoom, rotate, mirror, crop, rounded border, brightness / contrast / saturation / hue / gamma / sharpen
- **Title packages**: reads GT `.gtzip` / `.xaml` documents, keeping template layout, animation, clocks, countdowns, scores, tickers and QR codes; **renders the `Effect` subtree** (blur / shadow / glow / skew through a hand-written separable convolution with bounding box, downsampling and a static cache); element overrides and 10 named presets
- **Data sources**: named values polled from a local file, an HTTP GET or a literal (250 ms floor) and bound into titles with `{{name}}`; a failed fetch keeps the last good value and flags it stale

### Switching

- Preview left / program right with a central transition column: quick play, cut, auto, fade / mix / wipe / cube zoom / zoom / fly / **Stinger**, FTB, four transition slots, horizontal T-bar
- **Stinger transition**: its own RGBA decoder keeps the clip's alpha (a black background is keyed to transparent), the programme switches at a configurable cut point inside the clip, and the clip audio can be muted or played
- Four downstream overlay layers (after the transition, before FTB) with full screen / picture-in-picture, geometry, opacity, transform, border and auto-hide
- Horizontal input strip: live thumbnails, numbering, close / quick play / cut / loop, overlay layers 1–4 / audio / properties
- PlayList (per-item duration and transition), MultiView, second-screen program output, snapshots
- **PTZ control**: VISCA over IP (UDP 52381) with an asynchronous command queue, 8-way pan / tilt, zoom, focus and 6 presets saved with the project
- **Telestrator**: freehand / line / arrow / rectangle / ellipse / text strokes in normalised programme coordinates with an optional fade, drawn above the overlays but kept out of MultiCorder's clean recording
- One-click landscape / portrait canvas switching (1920×1080 / 1080×1920 / 1080×1080 / 720×1280 and more)
- 20 assignable keyboard shortcuts with key lookup, conflict detection and restore defaults

### Audio

- **48 kHz six-bus mixing**: every input's PCM is linearly resampled from its source rate to 48 kHz stereo, run through its processing chain, summed with gain / mute / solo and written to the buses; every bus emits a continuous stream (silence included), so the audio track keeps the same duration as the video track
- **Per-input DSP chain** (fixed order): high-pass / low-pass (12 dB per octave) → four parametric EQ bands (RBJ biquads, ±18 dB, Q 0.2–8) → noise gate (downward expander) → compressor (6 dB soft knee, 1:1–20:1) → equal-power pan → fader → bus sends; state survives block boundaries and parameters ramp over 20 ms blocks, so moves never click
- **A–F buses**: the PGM master bus plus AUX 1–5. Each strip routes its input into any combination with the PGM / AUX row; the AUX sends are post-fader and pre master fader, each with its own level and mute
- **Master limiting**: a zero-latency feedback peak limiter at −0.5 dBFS. No look-ahead, because look-ahead would delay the mix against the picture; the limiter acts on the sample that overshoots
- Mixer channel strips: number, name, gain in dB, vertical fader (−60…+12 dB), mute / solo, a **live peak meter** (150 ms hold, then a 6 dB step-down), a DSP button and the PGM / AUX routing row
- Master fader and mute button, plus a scaled master meter (0 / −6 / −12 / −24 / −48 dB)
- Audio sources: media files, video playlists and video delay feed in through `QAudioBufferOutput`; cameras and audio inputs capture a device through `QAudioSource`
- **Recording / streaming carry audio**: the chosen bus reaches ffmpeg through a loopback TCP port (stdin already carries raw video) at AAC 192 kbps by default. Each recording or stream opens its own audio feed, and stopping closes the feed before ffmpeg ends so the container finalises
- Monitoring: the mix bus can be played on a chosen output device; use headphones to avoid feedback

### Output and control

- **Recording**: ffmpeg H.264 + AAC in MP4 / MKV, with video bitrate, audio bitrate, recording bus and fragmented MP4 options; `RecordingInfoDialog` shows live state and file information
- **Streaming**: RTMP / RTSP / SRT / UDP / RIST, with the container chosen from the URL; **multiple destinations**, each with its own size, frame rate, bitrate, encoder and audio bus
- **Encoder probe**: one asynchronous `ffmpeg -encoders` probe per process, candidates ordered NVENC → QSV → AMF → libx264 → mpeg4, tried per target and downgraded when the first packet fails, with the reason reported in the status bar
- **Stream health**: one worker thread and one bounded frame queue per target (oldest frame dropped and counted), write fps / actual bitrate / dropped frames / reconnect count, and exponential-backoff reconnects
- **MultiCorder**: one clean H.264 file per selected input
- **Web controller**: built-in HTTP service and touch remote page; `/api/status`, `/api/cut`, `/api/auto`, `/api/input/<name>`, `/api/transition/<name>`, `/api/snapshot`, `/api/alert`; token and LAN switch
- **Tally**: UDP / TCP / serial `PROGRAM` / `PREVIEW` / `CLEAR`, re-sent after a reconnect
- **Scripting**: a JavaScript host exposing `mixvera.cut / auto / preview / setTitle / overlay / snapshot / record / stream / alert / log / status`
- **Activators**: rules mapping `program.changed`, `preview.changed`, recording / streaming start and stop, `input.added` and `replay.started` to switching, overlay, snapshot, record and stream actions
- **Alert overlay**: fades a banner at the configured alert layer (1 = top, 4 = bottom), triggerable from settings, scripts, activators or the web remote

### Themes

- **Charcoal** (default): charcoal surfaces with an orange control accent
- **Yami**: blue-grey surfaces with a blue accent
- **Daylight**: high-contrast light surfaces for bright rooms
- 47 colour / icon tokens drive one QSS template and every custom-painted widget; the settings dialog previews a theme as it is selected

## Requirements

- Windows 10/11 x64
- Qt 6.8.3 MinGW (Core / Gui / Widgets / Multimedia / Network / SerialPort / Qml)
- MinGW 13.1, CMake ≥ 3.28, Ninja
- ffmpeg (recording, streaming and the stream / DVD inputs). Lookup order: `MIXVERA_FFMPEG`, then `ffmpeg.exe` / `ffmpeg\bin\ffmpeg.exe` / `bin\ffmpeg.exe` beside the application, then `PATH`
- Optional: NDI 6 runtime (NDI inputs), desktop PowerPoint (PowerPoint input), Microsoft Edge (browser inputs)

## Building from source

```powershell
cmake --preset windows-mingw
cmake --build --preset windows-mingw
ctest --test-dir build/mingw --output-on-failure
```

The Qt, MinGW and Ninja paths live in `CMakePresets.json`; adjust them for your installation.

Run directly (with Qt on `PATH`):

```powershell
.\build\mingw\Mixvera.exe
```

A Chinese system shows Chinese automatically; the language and theme can also be forced:

```powershell
.\build\mingw\Mixvera.exe --lang en
.\build\mingw\Mixvera.exe --lang en --theme yami
.\build\mingw\Mixvera.exe --theme daylight --show-mixer
```

### Command-line options

| Option | Effect |
| --- | --- |
| `--project <file>` | Load a project at start-up |
| `--canvas WxH` | Override the canvas size (e.g. `1080x1920`) |
| `--mode landscape\|portrait` | Start in a canvas orientation |
| `--lang zh_CN\|en` | Force the language (same as `MIXVERA_LANG`) |
| `--theme charcoal\|yami\|daylight` | Force the theme (same as `MIXVERA_THEME`) |
| `--show-mixer` | Expand the mixer at start-up |
| `--no-restore` | Ignore the previous session and use the default project |
| `--screenshot <path>` | Save a main-window screenshot after a delay and quit |
| `--settings-screenshot <path> --settings-page N` | Open a settings page and capture it |
| `--add-input-screenshot <path> --add-input-category N` | Open the Add Input dialog on a category and capture it |
| `--dump-ui <path>` | Write the widget tree (class, object name, geometry, text) |

### Building the portable package

```powershell
powershell -ExecutionPolicy Bypass -File scripts\package.ps1
```

The script builds, stages into `build/dist/Mixvera-<version>-windows-x64`, runs `windeployqt --compiler-runtime`, verifies the dependencies, writes the zip, and finally launches the staged exe with a PATH containing only system directories and every Qt plugin variable cleared. The zip is only written when that screenshot smoke test passes.

Four things let the package start on a machine with neither Qt nor MinGW:

| Measure | What it prevents |
| --- | --- |
| `Mixvera.exe` links with `-static-libgcc -static-libstdc++` | Its import table no longer lists `libgcc_s_seh-1.dll` or `libstdc++-6.dll` |
| A `qt.conf` in the package (`Prefix = .`, `Plugins = .`) | Another Qt application on the target machine pointing `QT_PLUGIN_PATH` somewhere else |
| `QT_PLUGIN_PATH` is pointed back at the application directory at start-up | The same problem, as a second line of defence |
| A dialog explains a missing `platforms\qwindows.dll` | Qt used to abort silently and the user saw nothing |

`-Ffmpeg <ffmpeg bin directory>` places `ffmpeg.exe` / `ffprobe.exe` under `ffmpeg\bin\` in the package, so the target machine needs no ffmpeg installation at all.

### Updating translations

```powershell
# 1. Extract new strings (existing translations are kept)
D:\Qt\6.8.3\mingw_64\bin\lupdate.exe apps src -ts translations\mixvera_zh_CN.ts

# 2. Check translations\mixvera_zh_CN.ts: every context must be
#    mixvera::ui::ClassName (Qt looks translations up by namespace)
# 3. Compile and rebuild
D:\Qt\6.8.3\mingw_64\bin\lrelease.exe translations\mixvera_zh_CN.ts -qm translations\mixvera_zh_CN.qm
cmake --build build\mingw
```

## Project file

A project is plain JSON (schema in `core/project.cpp`): canvas size and frame rate (landscape, portrait or square), every input with its capture parameters (keying region and input effects included), title styles and package paths, package element overrides (`titleText:` / `titleColor:` / `titleImage:`), named title presets, scene layer geometry, PGM/PVW, transition settings (including the Stinger slot), the four overlay layers, the play list, per-channel DSP and bus routing, PTZ cameras and presets, data sources, stream targets and output configuration. `File → Open Project…` opens any project, and `--project` loads one at start-up.

## Tests

15 test targets, all passing (`ctest --test-dir build/mingw`):

| Target | Coverage |
| --- | --- |
| `mixvera_core_tests` | Switching and T-bar release logic |
| `mixvera_project_tests` | Project JSON round-trip, default-project validity, layer geometry, Fly/Cube transition keys, overlay round-trip and stale-input cleanup |
| `mixvera_ui_smoke_tests` | The real UI: default project, CUT/AUTO/T-Bar, monitor frames, non-recursive scene selection, overlay button toggles, snapshot to disk, portrait canvas switch, caption stepping, keying parameter round-trip, title preset save / switch / delete, all 21 Input Select categories, UI recording to disk, all three theme stylesheets complete and applied |
| `mixvera_new_services_tests` | AppSettings JSON round-trip and clamping, ReplayBuffer, web controller HTTP / auth / forms, tally UDP and re-send after reconnect, script host, alert layer painting, the 20 settings pages in order and AppSettings control round-trip |
| `mixvera_media_tests` | Screen capture frames, window enumeration, non-black composited capture, seven title styles, portrait caption sizing, countdown / score details, green and blue keying, keying into a lower scene layer, overlay pixel compositing, Fly/Cube transition rendering, title package frames and .NET clock formats, QR structure, DataChangeIn animation, text updates keeping the animation clock, mix-bus gain / mute / solo and clipping, 44.1 kHz resampling, the loopback TCP audio feed, ffmpeg recording output, and a recording file carrying a stereo AAC track (verified with ffprobe) |
| `mixvera_title_effects_tests` | `Effect` attribute parsing and serialisation, an unknown effect still rendering its artwork, shadow / glow / blur / skew / flip frames, the margin covering the spread, package subtree rendering and override replacement, a static title caching its effect work, glow cost at 1080p, premultiplied edges staying bright |
| `mixvera_chroma_region_tests` | Whole-frame / rectangle / polygon parsing and parameter round-trip, a malformed polygon falling back to the rectangle, outside pixels byte-identical, the polygon mask rasterised once, region parameters staying in the `chroma` prefix (no device rebuild), the compositor honouring the region |
| `mixvera_audio_dsp_tests` | EQ magnitude against the RBJ target, high-pass / low-pass corners, the gate closing and opening, compressor ratio, the limiter never exceeding its ceiling, zero limiter latency, the fader ramping without steps, the pan taper, state surviving block boundaries, a bypassed chain staying transparent |
| `mixvera_audio_bus_tests` | An AUX feed carrying only inputs routed to it, the master feed ignoring AUX-only inputs, a bus fader scaling only its own feed, the limiter capping the bus, pre- and post-fader channel meters, the project round-tripping mix state, the audio service storing DSP and routing |
| `mixvera_encoder_probe_tests` | Parsing the encoder table, detecting hardware encoders, hardware-first candidate order, the probe narrowing to what ffmpeg offers, a failed probe keeping software only, arguments matching the encoder family, readable display names |
| `mixvera_stream_targets_tests` | Protocol from the URL scheme, short protocol names, HEVC refused on plain RTMP, format arguments following the protocol, URL composition, the frame queue dropping the oldest, capacity shrinking, output size following the canvas aspect |
| `mixvera_stinger_transition_tests` | A cut point of 0 meaning half way, clamping to the clip, a black background becoming transparent with a soft edge, the player returning frames by index, the player keeping alpha instead of binarising, the cut landing within one frame at every rate, the audio mode key round-trip |
| `mixvera_visca_client_tests` | The packet header and sequence, short or mismatched datagrams rejected, pan / tilt encoding both axes, the canonical stop commands, preset store and recall, queuing without an endpoint, held repeats deduplicated, timing out without a camera |
| `mixvera_telestrator_tests` | Strokes staying in normalised coordinates, composition landing on the mapped pixel, clear restoring the frame exactly, a click without movement leaving nothing, strokes fading and expiring, the mapping rejecting the letterbox bars, text strokes surviving a resize |
| `mixvera_data_sources_tests` | Placeholders replaced, unknown placeholders staying visible, nested braces not re-expanded, a literal source feeding its value, a file source trimming the trailing newline, a missing file keeping the last value and flagging it stale, the interval clamped to the minimum, the binding table reaching the renderer |

## Current boundaries

- Mixing has **no look-ahead limiting, true peak or EBU R128 loudness**; the master limiter is a zero-latency feedback peak limiter at −0.5 dBFS. There are no buses beyond A–F and no per-bus EQ or compression (the chain lives on the input side)
- Pre-fader AUX sends and a separately processed monitor mix are not implemented: AUX sends are post-fader and pre master fader
- DeckLink / AJA / Magewell capture cards need vendor SDKs and hardware, and are not implemented
- Keying covers the whole frame, a rectangle or a polygon, but there is no AI matting; difficult lighting or translucent objects still need similarity / smoothness / spill tuning
- Title packages render the `Effect` subtree (blur / shadow / glow / skew) but not the full `Layer.Composition` / `Storyboard.Animations` engine or `DataFlags` data binding; effect captions, transparent animation and online titles are not read either, and `.gtzip` supports stored and deflated entries only
- PTZ is VISCA over IP (UDP 52381) only: no ONVIF, vendor SDK or serial VISCA
- Annotations are drawn over the final picture and stay **out of** MultiCorder's clean recording; a per-target "include annotations" switch is left for a later version
- HEVC works over SRT / UDP / RTP and over RTMP only with enhanced RTMP enabled; plain RTMP refuses it in the UI
- Browser inputs need a visible Edge window; PowerPoint input needs desktop Office
- NDI inputs need the NDI 5/6 runtime installed; Mixvera neither bundles nor downloads it
- The web controller is plain HTTP without TLS; enabling LAN requires a token or a loopback-only listener
- Mixvera depends on an external `ffmpeg.exe`; no binaries are bundled in the repository. `scripts/package.ps1 -Ffmpeg <ffmpeg bin directory>` places it under `ffmpeg\bin\` in the package

## Layout

```text
apps/mixvera          Application entry point
src/mixvera/core      Domain model, project serialisation, event bus, service container
src/mixvera/services  Input, switching, transition, audio, output, replay, device services
src/mixvera/control   JSON-RPC control protocol skeleton
src/mixvera/engine    Media engine abstraction (stub)
src/mixvera/ui        Qt UI, capture and compositing, recording, control services
translations          Qt .ts sources, compiled .qm and the resource manifest
resources             Embedded Qt resources such as icons
tests                 core / project / ui / media tests
docs                  Architecture, design, UI spec and usage notes
```

See [docs/ARCHITECTURE.en.md](docs/ARCHITECTURE.en.md), [docs/DESIGN.en.md](docs/DESIGN.en.md), [docs/UI-SPEC.en.md](docs/UI-SPEC.en.md) and [docs/DEMO.en.md](docs/DEMO.en.md).

## Licence

Third-party dependencies and their licences are listed in [THIRD_PARTY_NOTICES.en.md](THIRD_PARTY_NOTICES.en.md).
