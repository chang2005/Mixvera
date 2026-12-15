# Mixvera architecture

[简体中文](ARCHITECTURE.md) ｜ **English**

`0.9.1` keeps the "service kernel + Qt frontend + replaceable media engine" split: real capture, chroma keying, input effects, scene compositing, transition rendering, title packages, mixing and ffmpeg output all live in the UI layer, while the service layer stays Qt-free and unit-testable. The Chinese UI is loaded from an embedded `.qm` through Qt's `QTranslator`. Overlays and titles (0.5), the portrait canvas, keying, title packages and named presets (0.6), the new inputs, PlayList, per-layer overlay settings and the output window (0.7), stream / NDI / DVD / Instant Replay / PowerPoint / Virtual Set / browser inputs, MultiCorder, the web controller, tally, scripting, activators and alerts (0.8), the 48 kHz mix bus with audio in recordings (0.9), and the six-bus DSP, Stinger, PTZ, telestrator, data sources, hardware encoding and multi-target streaming of 0.9.1 all left the service interfaces unchanged.

## Layout

```text
apps/mixvera          Entry point (--screenshot / --settings-screenshot / --add-input-screenshot / --dump-ui / --project)
src/mixvera/core      Domain model, project serialisation, event bus, service container, lifecycle
src/mixvera/services  Input, switching, transition, audio, output, replay, device services
src/mixvera/control   JSON-RPC control protocol skeleton (not yet bound to the network)
src/mixvera/engine    MediaEngine abstraction and stub backend
src/mixvera/ui        Qt Widgets frontend (main_window / transition_bar / input_panel /
                      add_input_dialog / settings_dialog …)
  ├─ media            Source providers, NDI runtime, replay buffer, chroma key (with region masks),
  │                   title packages / QR / Effect rendering, compositor, stinger player, telestrator,
  │                   VISCA client, ffmpeg recorder, encoder probe, multi-target streaming, mix bus,
  │                   audio DSP, audio meter and device capture
  └─ platform         Win32 window enumeration and capture
tests                 core / project / ui smoke / new services / media (15 targets)
third_party           nlohmann/json
```

## Layering rules

1. `core` has no Qt dependency: domain types, project JSON, services and the event bus all run in plain C++ tests.
2. `ui` never mutates business state outside `SwitcherService`; switching, transitions and audio go through the service layer.
3. `ui/media` is this version's rendering core: capture → cache → composite → transition → display/output, one timeline.
4. `MediaEngine` remains the backend abstraction point; it is still a stub, and a future external engine adapter can replace the `ui/media` capture implementations without touching the UI.

## Data flow of one display tick

```text
MainWindow::tick()                     30 fps (follows the project fps)
  ├─ InputService::inputs()            every input, scenes included
  ├─ Compositor::sync(inputs)          rebuild providers on change, hand down the canvas size
  ├─ Compositor::refresh(inputs)       pull the latest frame from each SourceProvider into the cache
  │    ├─ Screen / window: grabWindow
  │    ├─ Camera: QCamera + QMediaCaptureSession → QVideoSink
  │    ├─ Video: QMediaPlayer → QVideoSink (looping)
  │    ├─ Image: QImage
  │    ├─ Title: built-in styles painted with QPainter; package styles rasterised by TitlePackage::render
  │    ├─ Colour / test pattern: QPainter
  │    ├─ Keying enabled: applyChromaKey(frame) → premultiplied ARGB
  │    └─ fx* params present: applyInputEffects(frame) → crop / mirror / colour / transform / border
  ├─ AUTO running: advance position; on 100 % take() and reset
  ├─ renderInput(program) / renderInput(preview)
  │    └─ a Scene composites its items in order using 0..1 normalised geometry
  ├─ Transition running: mix(program, preview, kind, position)
  │    └─ Stinger: the StingerPlayer's RGBA frame composites over the mix by position,
  │       and take() fires once position ≥ cut point (same place and frame as AUTO)
  ├─ FTB: fadeToBlack
  ├─ applyOverlays(PGM)               per layer full screen / PIP / transform / border / auto-hide
  ├─ Telestrator::compose(PGM)        annotations above the overlays, never into MultiCorder
  ├─ StageView::setFrame(PGM / PVW)
  ├─ ProgramOutputWindow::setFrame(PGM) second screen (optional)
  ├─ MultiviewWindow::setTiles(...)   refreshed only while visible
  ├─ StreamOutput::submit(PGM, …)     per target: scale → bounded queue → worker thread
  ├─ Recorder::submit(PGM)            → ffmpeg stdin (recording / MultiCorder)
  └─ AudioEngine::setChannels(...)    → mixer levels (audio is mixed by the engine's own 20 ms timer)
```

Thumbnails refresh every six ticks (about 5 fps) and only rescale; they never re-capture.

Transition progress is driven by the same tick: AUTO computes it from a `QElapsedTimer`, T-BAR takes it straight from the slider, and at 100 % `SwitcherService::take()` swaps PGM/PVW and resets the progress. The AUTO completion check must run before both the sampling and rendering buses: otherwise the finishing frame still renders the old program and the new one only appears a tick later, producing a one-frame flashback. `Quick Play` goes through `Compositor::restart(id)` → `SourceProvider::restart()`, resetting playback position or clocks without rebuilding the capture source. Batch adding in Input Select is driven by `AddInputDialog::count()`, and `MainWindow::onAddInput()` gives every copy a unique id and a non-duplicate name.

## Domain model

```c++
InputKind: Unknown | TestPattern | ScreenCapture | WindowCapture | Camera |
           Image | MediaFile | Photos | ImageSequence | VideoPlaylist |
           VideoDelay | Title | Color | Scene | DeckLink | Ndi | Stream |
           Dvd | PowerPoint | VirtualSet | Browser | Replay

InputDescriptor {
  id, name, kind, active
  params  // monitor / window / device / file / folder / files / fps / interval /
          // delaySeconds / text / color / size / align / captions / tickerSpeed /
          // chroma* (keying) / fx* (position, crop, border, colour) / category /
          // package / titleText:* / titleColor:* / titleImage:* /
          // titlePreset:* / titlePresetActive / titlePresetChanged
  items   // Scene only: {inputId, x, y, width, height, opacity, visible}
  hasAudio, volumeDb, muted
}

Project {
  name, canvas { width, height, fps }   // portrait / landscape / square comes from the size
  inputs[]
  programId, previewId
  transition { kind, durationMs }
  overlays[4] { layer, inputId, enabled, mode, x, y, width, height, opacity,
                panX, panY, zoomX, zoomY, rotate, borderWidth, borderRadius,
                borderColor, durationMs }
  playlist { name, items[{inputId, durationMs, transition, transitionDurationMs}],
             loop, manual, clearOverlays }
  stinger { path, cutPointMs, audio, durationMs }        // 0.9.1
  audio { channels[{id, gainDb, muted, solo, pan, mixerMask, dsp}],
          buses[6]{gainDb, muted}, recordingBus }         // 0.9.1
  ptz { cameras[{name, address, port, panSpeed, tiltSpeed, zoomSpeed,
                 presets[6]{pan, tilt, zoom, focus}}] }   // 0.9.1
  dataSources[{name, kind(literal|file|http), source, intervalMs, enabled}]  // 0.9.1
  streamTargets[{enabled, name, url, key, scaleHeight, fps, bitrateKbps,
                 encoder, codec, enhancedRtmp, audioBus}]  // 0.9.1
  outputs { recordingDirectory, streamUrl, streamKey, recordingBitrateKbps,
            recordingFragmented, recordingContainer, audioBitrateKbps,
            externalScreen, externalAlwaysOnTop, externalHideCursor }
}
```

A scene is an input with `kind == Scene`, so the switch target is always an input id: input switching and scene switching share one state machine and the existing `SwitcherService` tests did not need rewriting.

## Capture and compositing

- `SourceProvider` has one job: return the latest frame. Device-backed providers (cameras, players) update a cached frame from callbacks, so callers never block.
- `Compositor` owns two maps, `id → provider` and `id → latest frame`; `sync()` only rebuilds a provider when the kind or its parameters change.
- Compositing uses `drawCover` (scale to fill, centred crop); layer opacity comes from `SceneItem::opacity`.
- Transitions work at frame level: Fade blends opacity, Wipe clips a rectangle, Slide translates both frames, Zoom cross-scales.

## Canvas, keying and captions

- **Canvas**: `Project::canvas` is the single size source. `MainWindow::setCanvasSize()` clamps the size, updates the project and the "View → Portrait Canvas" check state, calls `Compositor::setCanvasSize()`, refreshes the monitors and saves; the settings dialog and `--canvas` are only entry points. Recording, streaming and snapshots consume the compositor output, so the output size follows the canvas automatically.
- **Canvas-aware providers**: `SourceProvider::setCanvasSize(QSize)` is a no-op by default; `TitleProvider` uses it to compute `unit = canvasWidth / 1280` and scales fonts, margins, cards and ticker speed, so captions stay inside a portrait frame.
- **Keying**: `ui/media/chroma_key.{hpp,cpp}` defines `ChromaKeySettings`, `inputSupportsChromaKey()` and `applyChromaKey()`. `Compositor::refresh()` keys screen / window / camera / image / video frames before caching them; the output is `Format_ARGB32_Premultiplied` so `QPainter` composites it directly. The algorithm compares normalised RGB chroma (not raw Cb/Cr): similarity sets the threshold, smoothness the feather and spill suppression pushes the key channel down.
- **Parameter stability**: `Compositor::providerParams()` strips every `chroma*` key, so tuning the key never rebuilds a camera or capture provider and the picture never blinks.
- **Region keying (0.9.1)**: `ui/media/chroma_region.{hpp,cpp}` parses `chromaRegionMode` / `chromaRegionRect` / `chromaRegionPoints` into a `ChromaRegion`. The rectangle shrinks the per-pixel loop to the ROI; the polygon is rasterised with `QPainterPath` into a 1-bit `Format_Mono` mask **when the parameters change** and cached, so each frame only looks the mask up. All three keys start with `chroma`, so they stay inside `providerParams()`'s strip list.
- **Captions**: the `caption` / `ticker` title styles are painted by `TitleProvider`; `captions` holds the multi-line text and `captionIndex` the current line. Stepping captions from the input strip context menu writes both `captionIndex` and `text`, and both persist with the project.
- **Cost**: keying runs per frame on the UI thread, about two million pixels per 1080p frame, sharing one timeline with capture and compositing; low-end machines drop frames on 4K inputs, and a later version moves capture, keying and compositing to worker threads.

## Input effects, PlayList and the output window (0.7)

- **Input effects**: `ui/media/input_effects.{hpp,cpp}` defines `InputEffectsSettings`, `inputEffectsSettings()`, `inputEffectParam()` and `applyInputEffects()`. The order is crop → mirror → colour / sharpen → pan / zoom / rotate → border → premultiplied ARGB; neutral settings return early without copying the frame. `Compositor::providerParams()` strips `fx*` and `category`, so like `chroma*` they never rebuild a provider.
- **New inputs**: `source_providers.cpp` gained `PhotosProvider` (slide show on a `QElapsedTimer`), `ImageSequenceProvider` (frames at the configured fps), `VideoPlaylistProvider` (`QMediaPlayer` plus a file list) and `VideoDelayProvider` (`QMediaPlayer` looping decode plus a `std::deque` frame queue capped at 900 frames). All four implement `SourceProvider` and leave the compositor interface alone.
- **PlayList**: `Playlist` is project state and `PlaylistDialog` only edits it; `MainWindow::tick()` advances it with a `QElapsedTimer` when not manual, and `playlistActivate()` applies each item's transition and duration, optionally clearing overlays. The first item cuts, the rest use `TransitionService`, and the original transition is restored when playback ends.
- **Per-layer overlays**: `Compositor::applyOverlays()` draws layers 1→4; `OverlayMode::PictureInPicture` uses a normalised rectangle, transforms apply about the target centre and the border is drawn separately after the image. `OverlaySettingsDialog` edits all four layers and writes them back to the project; `MainWindow` implements auto-hide with `overlayClocks[4]`.
- **Output windows**: `ProgramOutputWindow` is a frameless full-screen `QWidget` that letterboxes the program frame by screen, with always-on-top and hidden cursor; `MultiviewWindow` paints Program / Preview plus an input grid and is refreshed by the tick only while visible. Neither participates in the recording pipeline.
- **Presets and shortcuts**: `MainWindow::writeSession()` always writes the AppData session file, while `savePreset()` writes a user preset and clears the dirty flag; `maybeSavePreset()` asks before new / open / close. `ShortcutBinding` plus a `QAction` registry replaces hard-coded `QShortcut`s, bindings live in `QSettings`, and the settings dialog edits them and detects conflicts.

## Input backends, control and settings (0.8)

- **Provider dispatch**: the factory in `source_providers.cpp` first checks `isLiveProviderKind()` and hands Stream / DVD / PowerPoint / VirtualSet / Browser / Ndi / Replay to `live_providers.cpp`; everything else keeps the 0.7 Qt Multimedia and painted providers. Every provider still only implements `frame()` / `update()` / `restart()` / `setCanvasSize()`.
- **Stream and DVD**: `FfmpegVideoProvider` accumulates `rawvideo bgra` frames on the child process's stdout and slices them by `WxH×4`; `scale/pad/fps` make any source size fill the canvas. `findFfmpeg()` is checked before starting, and a missing binary yields an error frame instead of a crash.
- **NDI**: `ndi_runtime.{hpp,cpp}` defines the minimal structures matching the SDK layout and binds `NDIlib_initialize` / `find_create_v2` / `recv_create_v3` / `recv_capture_v2` through `QLibrary::resolve`. `NdiReceiver` only discovers, connects, receives and decodes UYVY; `NdiProvider` wraps it as a provider. Library search and error text live in `ndiRuntimeInfo()`, which Settings → Decoders reuses to show status.
- **Instant Replay**: `replay_buffer.{hpp,cpp}` keeps JPEG frames in a ring; `MainWindow` pushes the program frame each tick via `programReplayBuffer()`, and `ReplayProvider::frame()` advances a cursor by `replaySpeed`, looping or holding the last frame at the end. The buffer is only written while an Instant Replay input or the replay feature is in use.
- **PowerPoint / Virtual Set / Browser**: all three live in `live_providers.cpp`. PowerPoint runs a PowerShell COM export to PNG through `QProcess` and polls the directory; Virtual Set combines `QCamera`, `applyChromaKey()` and a background image, and `Compositor` skips a second key for `InputKind::VirtualSet`; Browser finds the Edge app window with `CreateToolhelp32Snapshot` / `EnumWindows` and blits it with `PrintWindow` into a DIB.
- **MultiCorder**: `MultiCorderDialog` only collects input ids and a directory; `MainWindow` creates one `Recorder` per id and calls `renderInputFrame()` then `submit()` for each on every tick. Closing the dialog or the main window stops them all so no ffmpeg process is left behind.
- **Web / tally / scripting**: `WebController` parses minimal HTTP/1.1 on a `QTcpServer`, `TallyService` sends newline-delimited text over UDP / TCP / serial and `ScriptRunner` exposes a whitelisted command set through `QJSEngine`; `MainWindow` injects the callbacks for all three so they are testable headless. `AlertOverlay` is pure `QImage` post-processing with no window dependency.
- **Applying settings**: `AppSettings::toJson()` / `fromJson()` clamp boundaries and `load()` / `save()` use `QSettings`; `MainWindow::applyAppSettings()` is the single application point and restarts services, sets the tick interval, throttles thumbnails and applies decoder parameters.

## Title packages and presets

- **Package model**: `TitlePackage` in `ui/media/title_package.{hpp,cpp}` is a read-only document model. `load()` accepts `.gtzip` (a built-in read-only ZIP reader for `document.xml` / `resources.xml`, stored or deflated, rejecting encryption and Zip64), an uncompressed directory and a loose `.xaml` document; `render(canvas, textOverrides, colourOverrides, imageOverrides, animationSeconds, tickerSeconds, countdowns, dataChangeSeconds)` returns a transparent-background `QImage`.
- **Parsing**: `nodeFrom()` walks the document tree recursively, turning `Type` / `Dimensions` / `Location` / `Transform` / `Brush` / `Storyboard` into `Node` / `BrushData` / `AnimationData`; `storyboardFrom()` keeps only the entrance, `TransitionOut`, `DataChangeIn` and `DataChangeOut` kinds, ignoring `Continuous` / `Page1`. A `Transform Rotate` `x,y,z` triple uses the z component: an absolute value above 6.5 is degrees, anything else radians.
- **Painting**: `drawNode()` applies animation state (opacity, offset, scale, rotation, reveal clip) uniformly to containers and leaves; `drawTextNode()` handles font / alignment / wrapping, `drawImageNode()` fill / aspect, `drawTickerNode()` recursively finds the widest TextBlock in the template and scrolls it horizontally or vertically, and `drawQrNode()` calls `qr_encoder`.
- **Effect (0.9.1)**: `visualChildren()` no longer discards `*.Effects`; `title_effects.{hpp,cpp}` parses a serialised list such as `"Shadow:3:#8C000000:5,5;Skew:25,0"` into `TitleEffect`s, and `applyTitleEffects()` renders them **after the children are painted and before the group composites into its parent**, so existing opacity / rotate / scale / reveal animation still applies. The implementation is a hand-written separable convolution (horizontal then vertical pass) over `Format_ARGB32_Premultiplied`: colour is divided by alpha before the passes and multiplied back after, which is what keeps edges from darkening. Cost is bounded by the children's bounding box plus the effect spread (`effectMargin()`), radii above 8 are computed at a reduced scale, and a static title caches its result per (parameters, layout). An unknown `Type` renders its children unchanged and logs once.
- **Encoding**: `qr_encoder.{hpp,cpp}` implements ISO/IEC 18004 byte mode (ECC M, versions 1–10, RS over GF(256), interleaving, alignment patterns, format / version BCH, eight mask penalty rules) and returns the module matrix; more than 213 bytes returns empty.
- **Clocks**: `titlePackageClockText()` parses .NET custom formats with `ClockParts`; `{0:...}` supports `H/h`, `m`, `s`, `f/F`, `t/tt`, `d/M/y`, quoting, escapes and `%`, and the countdown uses the segment after `|`.
- **Inside the provider**: `TitleProvider::applyParams()` collects `titleText:` / `titleColor:` / `titleImage:` and `titlePresetChanged` and loads the `TitlePackage` on demand; `packageFrame()` drives animation with `packageClock_` / `tickerClock_` and picks `DataChangeIn` through `presetChangedMs_` when a preset changes. `update()` applies in place while the style and package path are unchanged, and `Compositor::sync()` relies on that to keep the animation clock running.
- **Presets**: `MainWindow::onTitleAction()` handles presetSave / presetNext / presetPrev / presetClear by snapshotting every element override into `titlePreset:<n>:...`; applying erases the current overrides, writes the preset, then sets `titlePresetActive` and `titlePresetChanged`. Presets persist in the project JSON.

## Output

`Recorder` starts ffmpeg through `QProcess`. Video arrives as `rawvideo/bgra` frames and is encoded with `libx264` (falling back to `mpeg4`); `WxH` comes from the project canvas, so a portrait project produces `1080x1920`:

```text
ffmpeg -f rawvideo -pix_fmt bgra -s WxH -r FPS -i pipe:0
       -f s16le -ar 48000 -ac 2 -i tcp://127.0.0.1:PORT
       -c:v libx264 -b:v BITRATE -maxrate BITRATE -bufsize 2×BITRATE -g FPS×2
       -c:a aac -b:a 192k ...
```

`RecordingOptions` carries the container (MP4 / MKV), bitrate, fragmented MP4 and `audioPort`; `audioPort == 0` falls back to `-an`. MKV uses `-f matroska`, fragmented MP4 uses `-movflags +frag_keyframe+empty_moov+default_base_moof` and plain MP4 uses `+faststart`. Recording and streaming each get their own process, and the same frame is written to both. The stop order is **close the audio feed first, then stdin**: ffmpeg only finalises once both inputs end, and otherwise the container header is never written and the file stays at 0 bytes.

0.9.1 splits this argument building into three layers shared by recording and every stream target:

- **`EncoderProbe`** (`ui/media/encoder_probe.{hpp,cpp}`) runs `ffmpeg -hide_banner -encoders` once on a background thread, parses the encoder names and caches them for the life of the process; `candidates(codec)` returns "hardware first → software → mpeg4" and `encoderArguments()` emits the options each encoder family actually understands (NVENC, QSV, AMF and libx264 differ). Being listed does not mean it initialises, so the start path is **probe → attempt → verify the first packet → downgrade and rebuild**, fully asynchronous, with no `waitForFinished` on the UI thread.
- **`StreamOutput`** (`ui/media/stream_output.{hpp,cpp}`) pairs one `StreamWorker` and one `FrameQueue` per target. The worker lives on its own `QThread` and `enqueue()` is a queued call; a full queue drops the oldest frame and counts it, replacing 0.8's silent skip with back pressure. Health (write fps, actual bitrate, dropped frames, reconnect count) is polled once per tick, and a dropped connection reconnects with exponential backoff of 1 / 2 / 4 / 8 / 15 s.
- **Protocol × codec matrix**: `streamProtocol()` derives the protocol from the URL scheme and `protocolSupportsCodec()` refuses HEVC on plain RTMP (offered only with enhanced RTMP, labelled best effort). `formatArguments()` picks the muxer: SRT / UDP / RTP / RIST → `mpegts`, RTSP → `rtsp` + TCP, everything else → `flv`.

## Audio

`ui/media/audio_engine.{hpp,cpp}` is the 0.9 mix bus, a process-wide singleton (`programAudioEngine()`) started and stopped by `MainWindow`:

- **Input**: `submit(inputId, format, data)` accepts PCM at any sample rate, channel count or sample format and normalises everything to 48 kHz stereo float (`sampleAt()` handles Int16 / Int32 / Float / UInt8, and mono is copied to both sides).
- **Resampling**: linear interpolation; `position` advances in source frames at a step of `sourceRate / 48000`, and the consumed prefix is trimmed from `native` immediately so it cannot grow without bound.
- **Per-input DSP (0.9.1)**: `AudioDspChannel` in `ui/media/audio_dsp.{hpp,cpp}` processes one 960-frame stereo block through a fixed order: high-pass / low-pass (RBJ biquads, 12 dB per octave) → four peaking bands → noise gate (downward expander with a per-sample envelope) → compressor (6 dB soft knee, per-sample envelope) → equal-power pan → fader ramp. Biquad and envelope state is kept per input id and only reset when the sample rate or channel count changes, so a varying frame count never breaks a filter; `configure()` runs once per block, which makes parameter changes take effect at 20 ms granularity, and the fader ramps linearly from the previous block's gain to its target instead of stepping.
- **Summing and six buses**: each 20 ms tick takes the smallest number of frames available across channels, runs every channel's DSP, then accumulates into the buses selected by `mixerMask`: bit 0 is PGM and bits 1–5 are AUX 1–5. Each bus is scaled by its own fader gain, passed through `AudioLimiter` (a −0.5 dBFS zero-latency feedback peak limiter) and written as Int16. Any solo restricts the mix to soloed channels.
- **Multiple consumers**: a `QAudioSink` for monitoring (`setMonitorDevice()`), plus `openBusFeed(bus)` giving every bus its own loopback `QTcpServer` so recording and each stream target can take a different bus. TCP rather than a named pipe because ffmpeg's stdin already carries rawvideo and Windows named pipes could not be opened by ffmpeg in testing; loopback TCP is stable on both ends. Each tick `write()`s then `flush()`es immediately, since the consumer is a separate process and cannot rely on this event loop.
- **Metering**: `meterLevel()` does a 150 ms peak hold with a 6 dB per-tick fall, shared by the master and channel meters; `MixerPanel::LevelMeter` adds visual smoothing on top. Channel strips also report pre- and post-fader peak / RMS and the compressor's gain reduction, and every bus has its own peak meter.
- **Source taps**: `MediaAudioTap` attaches a `QAudioBufferOutput` to a `QMediaPlayer` (media files, video playlists, video delay) while the player's own `QAudioOutput` stays at zero volume to avoid double playback; `DeviceAudioCapture` captures a device through `QAudioSource` (camera inputs and the audio input). Both feed the same bus, so the faders apply equally.
- **Boundaries**: no look-ahead limiting, true peak or loudness metering, no buses beyond A–F and no per-bus EQ or compression. `AudioService` owns gain / mute / solo, routing bits and DSP parameters, while the actual mixing happens in the UI-layer engine.

## Project persistence

`core/project.cpp` handles the JSON round-trip. `MainWindow` writes `%APPDATA%/Mixvera/project.json` after switching, adding or removing inputs and after settings changes, and again on exit; it reads it at start-up and falls back to `makeDefaultProject()` on failure.

## Stinger, PTZ, telestrator and data sources (0.9.1)

- **Stinger**: `core::TransitionKind::Stinger` and `core::StingerSlot` (clip path, cut point in milliseconds, audio mode, duration) entered the domain model; `TransitionService::release()` gained a Stinger branch that uses the slot's cut point instead of the 0.5 threshold. `StingerPlayer` in `ui/media/stinger_transition.{hpp,cpp}` is a separate decoder that asks ffmpeg for `rgba` rather than reusing `MediaFileProvider` (reads into `RGB32`, dropping alpha) or `live_providers` (fixed `bgra`). Frames arrive paced by `-re` at the canvas size and rate, so playback follows the transition clock without a second timer and without buffering the whole clip. `keyBlackToAlpha()` turns a black background transparent with a short ramp, which covers the common case of an RGB-only export. The program still switches inside `MainWindow::tick()` before `renderInput()`, exactly where AUTO does, with no extra timer.
- **PTZ**: `ui/media/visca_client.{hpp,cpp}` covers VISCA over IP (UDP 52381) only: an 8-byte header (payload type, length, big-endian sequence number) plus the classic VISCA payload, with the pure `viscaPacket()` / `parseViscaPacket()` helpers unit-tested. `ViscaClient` keeps one command in flight, times out after 1 s, retries 3 times and deduplicates held repeats, so a camera losing power cannot wedge the queue. `services/ptz_service.{hpp,cpp}` maps 8-way pan / tilt, zoom, focus, home and presets to commands and stores presets in the project; `ui/ptz_dialog.{hpp,cpp}` is the 8-way pad plus joystick and six presets, reachable from the Tools menu and the input strip context menu.
- **Telestrator**: `ui/media/telestrator.{hpp,cpp}` only stores strokes (freehand / line / arrow / rectangle / ellipse / text) in normalised programme coordinates plus fade timing; it owns no widget and no timer. `StageView` and `ProgramOutputWindow` map mouse events back to frame coordinates (`framePointFromWindow()` rejects the letterbox bars) and hand them over, and the main window calls `compose()` onto the programme frame each tick. That way the programme monitor, the fullscreen output and a snapshot share one drawing path. Annotations are drawn above the overlays but stay **out of** `renderInputFrame()`, so MultiCorder is unaffected.
- **Data sources**: `services/data_source_service.{hpp,cpp}` uses one repeating tick to check which sources are due; a local file, an HTTP GET and a literal all take the same path, and the interval is clamped to 250 ms. A failed fetch keeps the last good value and marks it `stale`, freezing the number on screen instead of replacing it with error text. Titles bind through the **existing `titleText:` key** with `{{name}}` placeholders, and `ui/media/data_binding` is the process-wide one-way table (main window writes, providers read) because title providers are rebuilt whenever an input changes and cannot hold a service pointer. Unknown placeholders stay as written so a typo is visible.

## Threading

Capture, compositing, mixing and recording writes all run on the UI thread, driven by timers; camera and video frames arrive in caches through Qt signals. The mix bus uses its own 20 ms timer, decoupled from the display tick, so a dropped frame never leaves a gap in the audio track.

0.9.1 adds two kinds of worker thread, both of which only wait on external processes and never touch UI state:

- **Stream writing**: one `StreamWorker` plus a bounded `FrameQueue` per `StreamOutput`. The UI thread only scales and enqueues, dropping the oldest frame and counting it when the queue is full; the worker `write()`s to ffmpeg's stdin on a `QThread`, so a slow socket cannot stall the tick.
- **Encoder probing**: `EncoderProbe` runs `ffmpeg -encoders` off the UI thread and reports back through a signal, removing the `waitForFinished` from the start path.

`ViscaClient` is an asynchronous `QUdpSocket` plus a queue but stays on the UI thread: datagrams are a few dozen bytes and commands are throttled to the camera's replies. 4K screen capture can still drop frames on low-end machines; moving capture and compositing to worker threads is left for later.

## Engine abstraction

`engine/media_engine.{hpp,cpp}` defines `MediaEngine` with `backendName()`. `MIXVERA_STUB_ENGINE` is always defined, so the application builds against the stub. The interface exists so an external engine (a hardware-accelerated pipeline, a remote renderer) can be plugged in without changing `core` or the UI contracts.

## The portable package and external dependencies

The release only promises "extract and run", and nothing else on the target machine:

- **Runtime**: `Mixvera.exe` links with `-static-libgcc -static-libstdc++`, so its import table holds only system DLLs and `Qt6*.dll`. `windeployqt --compiler-runtime` still adds `libwinpthread-1.dll`, which Qt itself needs, but the application no longer depends on it.
- **Qt plugins**: the package's `qt.conf` declares `Prefix = .` and `Plugins = .`. Before constructing `QApplication` — when `applicationDirPath()` is still empty — `main()` resolves its own directory with `GetModuleFileNameW` and, if `platforms\qwindows.dll` is present, overwrites `QT_PLUGIN_PATH` with it. A missing plugin produces a dialog in interactive mode and a stderr message plus exit code 1 for `--screenshot` and the other automation modes.
- **ffmpeg**: `findFfmpeg()` is the single entry point — `MIXVERA_FFMPEG`, then `ffmpeg.exe`, `ffmpeg\bin\ffmpeg.exe` and `bin\ffmpeg.exe`, then `PATH` — cached after the first call. Recording, streaming, DVD, MultiCorder and the stream inputs all use it.
- **Package verification**: before writing the zip, `scripts/package.ps1` launches the staged exe with a PATH containing only system directories and with `QT_PLUGIN_PATH` / `QT_QPA_PLATFORM_PLUGIN_PATH` cleared, and requires a screenshot within 60 seconds. "Works here, fails there" can no longer reach a release.
