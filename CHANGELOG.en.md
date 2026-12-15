# Changelog

[简体中文](CHANGELOG.md) ｜ **English**

## [0.9.1] — 2026-12-15

0.9.1 keeps the 0.9 mix bus as the centre and grows four capabilities around it: a per-input DSP chain feeding six buses (PGM + AUX 1–5), a Stinger transition with real alpha, PTZ over VISCA-over-IP, on-screen annotation and named data sources, hardware encoders with multiple independent stream targets, and `Effect` rendering plus region keying for titles. Everything is built on Qt, ffmpeg and Win32; no vendor SDK, ONVIF stack or CEF was added.

### Added

- **Per-input audio DSP** (`ui/media/audio_dsp.{hpp,cpp}`): a fixed chain of high-pass / low-pass (12 dB per octave) → four parametric EQ bands (RBJ biquads, ±18 dB, Q 0.2–8) → noise gate (downward expander, 5 ms attack) → compressor (6 dB soft knee, 1:1–20:1, 0–24 dB makeup) → equal-power pan → fader. Biquad and envelope state lives with the input and survives block boundaries, so a varying frame count never breaks continuity. Parameters ramp inside each 20 ms block, so fader moves and EQ changes never click
- **Six buses** (`core::AudioBus`): bit 0 of `mixerMask` is the PGM master bus, bits 1–5 are AUX 1–5. Every input routes into any combination from the PGM / AUX row on its mixer strip; the AUX sends are post-fader and pre master fader, each with its own level and mute in the send rack. `AudioEngine::openBusFeed()` gives each consumer its own loopback port, so recording and every stream target can take a different bus
- **Master limiter**: a zero-latency feedback peak limiter at −0.5 dBFS on every bus. No look-ahead, because look-ahead would delay the mix against the picture
- **Meters**: per-channel pre- and post-fader peak / RMS plus the compressor's gain reduction, and one peak meter per bus
- **Settings → Audio DSP** (page 11): the chain order, filter slopes, EQ range, gate and compressor behaviour, the bus rules and the recording-source bus selector
- **Mixer strip DSP and routing**: a `DSP` button opens that channel's editor, and the PGM / AUX row routes the input
- **Stinger transition** (`ui/media/stinger_transition.{hpp,cpp}`): `TransitionKind::Stinger` plus a `StingerSlot` (clip path, cut point in milliseconds, audio mode, duration). The clip gets its own RGBA decoder because the existing providers read BGRA into `RGB32` and drop alpha; a black background is keyed to transparent with a soft ramp so exported RGB stingers work too. The programme switches at the cut point inside the same `tick()` that runs AUTO, using the existing single `position` clock, so no second timer exists. Clip audio can be muted or played
- **PTZ over VISCA-over-IP** (`ui/media/visca_client.{hpp,cpp}`, `services/ptz_service.{hpp,cpp}`, `ui/ptz_dialog.{hpp,cpp}`): 8-byte VISCA-over-IP framing on UDP 52381 with the sequence number echoed by the camera, one command in flight at a time, 1 s timeout and 3 retries, held repeats deduplicated. 8-way pan / tilt, zoom, focus, home and 6 presets saved with the project. Reachable from Tools → PTZ Controls… (`Ctrl+Alt+P`) and from the input strip's context menu
- **Telestrator** (`ui/media/telestrator.{hpp,cpp}`): freehand, line, arrow, rectangle, ellipse and text strokes stored in normalised programme coordinates, so a stroke stays on the same part of the picture when the canvas, window or PGM / PVW assignment changes. The stage view and the external output map window coordinates back to the frame (letterbox bars rejected); strokes fade on a timer, and Tools → Telestrator (`Ctrl+Alt+T`) toggles the tool
- **Data sources** (`services/data_source_service.{hpp,cpp}`, `ui/data_source_dialog.{hpp,cpp}`): named values polled from a local file, an HTTP GET or a literal on one shared tick, with a 250 ms floor. Titles bind them with `{{name}}`; an unknown name stays visible so a typo shows up, and a failed fetch keeps the last good value and flags it stale. `ui/media/data_binding` is the one-way table the title providers read
- **Hardware encoders** (`ui/media/encoder_probe.{hpp,cpp}`): one asynchronous `ffmpeg -encoders` probe per process, candidates ordered NVENC → QSV → AMF → libx264 → mpeg4, and one shared argument builder that knows what each encoder family understands
- **Multiple stream targets** (`ui/media/stream_output.{hpp,cpp}`, `ui/stream_targets_dialog.{hpp,cpp}`): each target owns a `QProcess`, a writer thread, a bounded frame queue (oldest dropped and counted) and its own size, frame rate, bitrate, codec, encoder and audio bus. Health reports write fps, actual bitrate, dropped frames and reconnect count, with exponential-backoff reconnects; a hardware encoder that cannot open is downgraded to libx264 and the reason reaches the status bar. The protocol × codec matrix refuses HEVC on plain RTMP
- **Settings → Stream Targets** (page 13): destination list, per-target editing, and the protocol / codec notes
- **Title `Effect` rendering** (`ui/media/title_effects.{hpp,cpp}`): the `Effect` subtree is rendered instead of discarded — blur, shadow, glow and skew, plus flip. A hand-written separable convolution on premultiplied ARGB divides by alpha before and multiplies back after, so edges do not darken. Cost is bounded by the artwork's bounding box plus the effect spread, radii above 8 are computed at a reduced scale, and a static title caches its result so 300 frames cost one render. An unknown effect type renders its artwork and logs once
- **Effect editor**: the title element dialog gained an effect page (kind, amount, colour, offset, angle) that writes the same serialised form the package uses
- **Region keying** (`ui/media/chroma_region.{hpp,cpp}`): `chromaRegionMode` = `full` / `rect` / `polygon`, `chromaRegionRect` and `chromaRegionPoints`, all under the `chroma` prefix so changing them never rebuilds the capture device. The rectangle shrinks the pixel loop; the polygon is rasterised into a 1-bit mask once per parameter change and only looked up per frame. Pixels outside the region stay byte-identical
- **Settings → PTZ** (page 5) and **Settings → Data Sources** (page 6), bringing the dialog to 20 pages in a fixed order
- **Tools menu**: PTZ Controls…, Telestrator and Clear Annotations, all assignable shortcuts

### Fixed

- **Stinger cut point versus `TransitionService::release()`**: the old 0.5 completion threshold would have fired early for clips whose cut point is not the middle. `release()` now uses the slot's cut point and lets the stinger report completion
- **Alpha lost on the way to the screen**: both existing decode paths dropped alpha, so a stinger had no transparent area. The stinger's own decoder asks ffmpeg for RGBA and keeps it
- **Whole-frame keying only**: any input that needed a key over part of the frame had to be cropped first. Region keying removes that workaround
- **Discarded title effects**: packages using `Effect` rendered without their blur, shadow or glow; the subtree now renders

### Changed

- `MixerPanel::setChannelLevels()` was extended rather than replaced, so the 0.9 meters keep their ballistics
- `Project` keeps `version: 1`: DSP, bus, stinger, PTZ, data source and stream target fields are optional, and a 0.9 project loads unchanged
- The recorder and the streamer take the bus chosen in Settings → Audio DSP instead of always the master bus
- Version bumped to 0.9.1; all 15 test targets pass

### Known boundaries

- No look-ahead limiting, true peak or EBU R128 loudness; no buses beyond A–F and no per-bus EQ or compression
- Pre-fader AUX sends and a separately processed monitor mix are not implemented
- PTZ is VISCA over IP only: no ONVIF, vendor SDK or serial VISCA
- Annotations stay out of MultiCorder's clean recording; a per-target switch is left for later
- Title packages render the `Effect` subtree but not the full `Layer.Composition` / `Storyboard.Animations` engine or `DataFlags` binding
- HEVC works over SRT / UDP / RTP, and over RTMP only with enhanced RTMP enabled

### Tests

- Ten new targets, 15 in total: `mixvera_title_effects_tests`, `mixvera_chroma_region_tests`, `mixvera_audio_dsp_tests`, `mixvera_audio_bus_tests`, `mixvera_encoder_probe_tests`, `mixvera_stream_targets_tests`, `mixvera_stinger_transition_tests`, `mixvera_visca_client_tests`, `mixvera_telestrator_tests` and `mixvera_data_sources_tests`
- `mixvera_new_services_tests` now asserts the 20 settings pages in their fixed order
- `ctest --test-dir build/mingw` reports 15/15 passing

## [0.9.0] — 2026-12-15

0.9.0 turns audio from "meter only" into a real mix bus: every input's PCM is resampled to 48 kHz stereo, summed with gain / mute / solo, and sent both to the monitoring device and — with the video — into recordings and streams. It also fixes the missing-DLL failure that the 0.8.0 package showed on other computers.

### Added

- **48 kHz stereo mix bus**: `AudioEngine` in `ui/media/audio_engine.{hpp,cpp}` (process-wide `programAudioEngine()`) accepts PCM at any sample rate, channel count or sample format, normalises it to float and linearly resamples it to 48 kHz stereo. Every 20 ms tick it sums the channels, applies master gain, clips at ±1.0 and writes Int16. The bus always emits a continuous stream (silence when nothing plays), so the audio track matches the video track in length
- **Recording and streaming with audio**: `RecordingOptions::audioPort` makes `Recorder` open a second input — `-f s16le -ar 48000 -ac 2 -i tcp://127.0.0.1:PORT` — beside the rawvideo stdin, encoded as AAC at 192 kbps. `-an` only appears when audio is disabled
- **One audio feed per consumer**: `AudioEngine::openProgramFeed()` / `closeProgramFeed()` give each recording and each stream its own loopback port, so stopping one never interrupts another. Stopping closes the audio feed before stdin, which is what lets ffmpeg finalise the container (otherwise the file stays at 0 bytes)
- **Audio sources wired in**: `MediaAudioTap` pulls decoded PCM out of a `QMediaPlayer` through `QAudioBufferOutput` (media files, video playlists, video delay) while the player's own `QAudioOutput` stays at zero volume so nothing plays twice; `DeviceAudioCapture` captures a device through `QAudioSource`, and camera inputs pick up the camera's or capture card's audio device automatically
- **Live mixer metering**: every channel strip gained a peak meter, and the master output gained a fader and mute button. Meter ballistics are a 150 ms peak hold with a 6 dB per-tick fall
- **Settings → Audio Output**: a new PROGRAMME BUS card (master gain, master mute, whether the mix goes into recordings and streams); the device card text now says monitoring plays the mix bus
- **Persisted state**: `ProjectOutputs::audioBitrateKbps` and `AppSettings::masterGainDb / masterMuted / recordAudio` are saved with the project and the settings

### Fixed

- **Missing DLLs in the release package**: the 0.8.0 portable package relied on the MinGW runtime sitting beside the exe, so on a machine without Qt or MinGW it failed with "the code execution cannot proceed". `Mixvera.exe` is now linked with `-static-libgcc -static-libstdc++`, and its import table no longer lists `libgcc_s_seh-1.dll` or `libstdc++-6.dll`
- **Another Qt app hijacking the platform plugin**: if the target machine had ever installed a Qt application, its `QT_PLUGIN_PATH` made Mixvera load a mismatched `qwindows.dll` and abort. The package now ships a `qt.conf` (`Prefix = .`, `Plugins = .`), and `main()` points `QT_PLUGIN_PATH` back at the application directory before `QApplication` is constructed
- **A readable message when the plugin is missing**: a missing `platforms\qwindows.dll` no longer ends in a silent Qt abort. An interactive run shows a dialog saying the whole folder has to be extracted, not just the exe, and lists the paths that were checked; `--screenshot` and the other automation modes write to stderr and return 1, so the packaging script can never hang on a dialog nobody sees
- **ffmpeg located without PATH**: the new `findFfmpeg()` tries `MIXVERA_FFMPEG`, then `ffmpeg.exe`, `ffmpeg\bin\ffmpeg.exe` and `bin\ffmpeg.exe` beside the application, and only then PATH. Recording, streaming, DVD, MultiCorder and the stream inputs all share that one lookup
- **Monitoring text**: the audio page no longer claims to loop the selected input; it describes the mix bus

### Changed

- `AudioMonitor` (single-device loopback) is gone; the `AudioEngine` monitoring output replaces it
- The mixer hint and the audio page describe the mix bus instead of "audio is not mixed into the output"
- `scripts/package.ps1` rewritten: it writes `qt.conf`, optionally bundles ffmpeg (`-Ffmpeg <dir>`), copies the bilingual documents, and then launches the staged exe with a PATH containing only system directories and every Qt plugin variable cleared. The package is only written when that smoke test produces a screenshot
- Version bumped to 0.9.0

### Known boundaries

- Mixing is sample-level summing: no EQ, compression, gate or limiter, and no aux sends or multi-bus routing; anything above 0 dBFS clips
- Device capture takes the first two channels of the selected device; there is no channel mapping

### Tests

- `mixvera_media_tests` gained four cases: mix-bus gain / mute / solo and clipping, 44.1 kHz resampling, the loopback TCP audio feed, and a recording file carrying a stereo AAC track (`ffprobe` reports `channels=2`)
- All five test targets pass

## [0.8.0] — 2026-12-02

0.8.0 completed the inputs, settings pages and outputs that 0.7 still had as placeholders: DVD, NDI, Stream / SRT, Instant Replay, PowerPoint, Virtual Set and Browser / Video Call / Zoom all have working backends, and MultiCorder, SRT streaming, the web controller, tally, scripting, activators, alerts, audio monitoring and the decoder / performance settings are wired into the main window. No Qt HttpServer / WebSockets or vendor SDK was introduced.

### Added

- **Every Input Select category works**: all 21 types can be created, including DVD, NDI, Stream / SRT, Instant Replay, PowerPoint, Virtual Set, Web Browser, Video Call and Zoom, each with its own settings page, validation and input-strip name
- **Stream / SRT input**: `FfmpegVideoProvider` pulls RTSP / SRT / RTMP / UDP / HTTP through `QProcess` over a rawvideo BGRA pipe with a decode frame rate, reconnect and hardware-acceleration flags; `Recorder` chooses mpegts (SRT / UDP / RIST), RTSP or FLV from the URL when going the other way
- **NDI input**: `ndi_runtime` loads `Processing.NDI.Lib.x64.dll` from the standard NDI 5/6 runtime paths, `MIXVERA_NDI_RUNTIME` or `NDI_RUNTIME_DIR`, then discovers and receives sources in BGRA / BGRX / UYVY; a missing runtime shows a placeholder instead of crashing
- **DVD input**: ffmpeg `dvdvideo` over ISO / VIDEO_TS with looping and first-title playback; **PowerPoint**: PowerShell COM exports slides to PNG and rotates them on an interval; **Virtual Set**: camera + internal keying + background image + scaling; **Web Browser / Video Call / Zoom**: Edge `--app` window captured through Win32 `PrintWindow`
- **Instant Replay**: a process-wide JPEG ring buffer (10 fps, up to 30 s / 300 frames, 960×540, quality 76); `ReplayProvider` plays back by seconds, speed and loop, and the input strip double-click or Reset takes a new clip
- **MultiCorder**: the footer button opens `MultiCorderDialog`; tick inputs and pick a folder, and each input records through its own `Recorder` with the input name, timestamp and index in the filename
- **Every settings page landed**: Options (input defaults, auto add to scene / preview, PlayList and MultiCorder notes), Performance (preview / thumbnail frame rate), Decoders (auto / software / D3D11VA / CUDA / DXVA2 / Quick Sync plus NDI runtime status), Audio Output (devices, monitoring, levels), Web Controller (port, LAN, token, remote page), Tally Lights (UDP / TCP / serial, test), Activators (rule table), Scripting (JavaScript editor and run) and Alerts (text, duration, layer, colour, test)
- **Web controller**: a lightweight HTTP/1.1 service on `QTcpServer` exposing `/api/status`, `/api/cut`, `/api/auto`, `/api/input/<name>`, `/api/transition/<name>`, `/api/snapshot`, `/api/alert` and a touch remote page, with `?token=` and `Authorization: Bearer` plus optional LAN listening
- **Tally**: UDP / TCP / serial output of `PROGRAM <name>`, `PREVIEW <name>` and `CLEAR`, de-duplicated and re-sent on reconnect
- **Scripting and activators**: `QJSEngine` exposes `mixvera.cut/auto/preview/setTitle/overlay/snapshot/record/stream/alert/log/status`; `AppSettings` activator rules map `program.changed`, `preview.changed`, `recording.started/stopped`, `streaming.started/stopped`, `input.added` and `replay.started` to commands
- **Alert overlay**: `AlertOverlay` paints a fading banner at the configured alert layer (1 = top, 4 = bottom), triggerable from settings, scripts, activators or the web remote
- **Audio monitoring**: `AudioMonitor` pumped the selected input device to an output device as 20 ms PCM16 blocks with volume and an on/off switch; the meter followed the device chosen on the Audio Output page
- **Application settings persistence**: `AppSettings` stores input defaults, performance, decoders, audio, web, tally, activators, scripting and alerts; the main window applies them at start-up and the settings dialog restarts the affected services on OK; settings JSON export / import covers everything
- **Clean MultiCorder recording**: each input records its own rendered frame without program overlays, the alert banner or fade-to-black
- **SRT URL composition**: `srt://` / `rist://` append the key as a `streamid=` query parameter, UDP / RTP ignore it and RTMP-like URLs append it as a path segment
- **Build and tests**: a new `mixvera_new_services_tests` target (AppSettings JSON round-trip and clamping, ReplayBuffer, web controller HTTP and auth, tally UDP and re-send, script host, alert layer painting, the 16 settings pages and AppSettings control round-trip); the Input Select test now asserts all 21 categories are usable and checks the Stream / browser descriptors and parameters

### Changed

- `find_package` no longer asks for `Qt6::HttpServer`; the web controller uses `Qt6::Network`, avoiding a dependency on a missing Qt WebSockets
- `ScriptRunner` sets `QJSEngine::CppOwnership` explicitly, fixing a double free in the engine destructor when there is no parent object
- `MainWindow` funnels everything through `applyAppSettings()`: preview frame rate, thumbnail frame rate, auto add / preview, web / tally / audio monitoring and decoder settings take effect immediately, a decoder change restarts stream / DVD inputs, and closing stops MultiCorder, monitoring, web and tally
- Stream / DVD inputs honour the loop setting when the process exits: with looping off they no longer restart, and a placeholder explains the wait for the first frame instead of a black screen
- The web remote status lists every input (scenes included); the web controller page shows the real LAN IPv4 address
- Version bumped to 0.8.0; 966 translation source strings

### Known boundaries

- NDI needs the user to install the NDI 5/6 runtime; without it only a placeholder shows. DeckLink / AJA / Magewell still need vendor SDKs and capture hardware
- Browser inputs need Microsoft Edge and a visible application window; minimising or closing it stops the picture
- PowerPoint input relies on desktop PowerPoint COM export; without Office it reports an error
- Audio monitoring, MultiCorder and SRT streaming were built and unit tested but not soak tested against real capture cards or streaming servers
- A full audio engine / DSP / buses, PTZ, Telestrator, Stinger, data sources, hardware encoding and multi-destination streaming remained out of scope

### Tests

- All five test targets passed: `mixvera_core_tests`, `mixvera_project_tests`, `mixvera_ui_smoke_tests`, `mixvera_new_services_tests`, `mixvera_media_tests`
- Screenshots: `docs/demo/mixvera-0.8-workspace-zh.png`, `mixvera-0.8-input-stream-zh.png`, `mixvera-0.8-input-browser-zh.png`, `mixvera-0.8-settings-web-zh.png`, `mixvera-0.8-settings-tally-zh.png`, `mixvera-0.8-settings-activators-zh.png`, `mixvera-0.8-settings-scripting-zh.png`
