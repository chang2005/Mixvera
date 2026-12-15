# Mixvera 0.9.1 Roadmap

[简体中文](ROADMAP.md) ｜ **English**

> **Status: 0.9.1 is complete** — all four milestones landed (M1 title Effect and region keying, M2 audio DSP and multiple buses, M3 hardware encoding and multi-target streaming, M4 Stinger / PTZ / telestrator / data sources), all 15 test targets pass and the version is `0.9.1`. The acceptance criteria below stay as a regression checklist.

0.9 already connects the director workspace, 21 input kinds, seven transitions (the seven `TransitionKind` enumerators, laid out in the UI as nine variant buttons), four overlay layers, keying, title packaging, MultiCorder, streaming with audio, and the control surface — and it lands on a **single 48 kHz stereo programme bus**. 0.9.1 builds on that bus and adds four capabilities in the direction of a professional production switcher:

1. **Audio DSP and multiple buses** — from "sample-level summing" to A–F buses with real processing chains.
2. **Stinger / PTZ / telestrator / data sources** — the four interactions live production asks for most.
3. **Hardware encoding and multi-destination streaming** — one encoder becomes N independent targets, with hardware encoders selectable and health visible.
4. **Title Effect and regional keying** — title packaging actually renders the `Effect` subtree; keying accepts a rectangle or polygon region.

> 中文: [ROADMAP.md](ROADMAP.md)

The principle is unchanged, and in this version it matters more than ever: **the interface only shows data that really exists**. Every acceptance criterion below is written so it can be run, measured, and reproduced; what cannot be done goes into "Explicitly out of scope for 0.9.1" instead of onto the screen.

## Milestone overview

The four areas are ordered by **shared-file conflict, smallest first**; one commit per milestone, strictly sequential:

| Milestone | Area | New files | Main surface touched | Size |
| --- | --- | --- | --- | --- |
| M1 | Title Effect and regional keying | 5 | `media/title_package`, `media/chroma_key`, add-input dialog | Medium |
| M2 | Audio DSP and multiple buses | 4 | `media/audio_engine`, `domain_types`, mixer, settings, recording | Large |
| M3 | Hardware encoding and multi-destination streaming | 5 | `media/recorder` split, settings, project | Large |
| M4 | Stinger / PTZ / telestrator / data sources | 10 | `transition_service`, `compositor`, `stage_view`, `main_window`, `input_panel` | Large |

The order is not by importance; it is by **who touches the fewest other people's files**. M1 touches only the media layer and one dialog; M4 touches transitions, compositing, the stage view, the main window, the input panel and settings, so it goes last — by then the first three rounds' shared-file edits have settled and M4 competes with nobody.

### Why this order

- M1 fixes the visible image problems (blurry or unlit titles, keying that only works on the whole frame) first, so later screenshots and demo documents benefit.
- M2 before M3: every streaming target has to bind to an audio bus, so M2 builds the buses and M3 consumes them without going back.
- M3 before M4: stream-target health and reconnection are self-contained; finish them first so M4 can add the telestrator without also worrying about encoder threads.
- M4 last: it is the only area that touches the transition enum in `domain_types.hpp`, plus `compositor` and `stage_view` — the largest conflict surface.

## Shared-file conflict matrix

`main_window.cpp`, `settings_dialog.cpp`, `project.{hpp,cpp}`, `CMakeLists.txt` and `tests/CMakeLists.txt` are touched by **all four areas**. The rules:

- These five files change only **in that round's milestone commit**, never casually in another round.
- `app_settings.{hpp,cpp}` and `domain_types.hpp` are touched by three rounds (M2/M3/M4 and M1/M2/M4). New fields are always **appended**; existing field semantics never change.
- `translations/mixvera_zh_CN.ts` changes every round, committed per milestone, never in batches.
- The settings page count and label list in `tests/ui/test_new_services.cpp` are hard assertions (currently `QCOMPARE(nav->count(), 16)`). **Any round that adds a settings page must update it in the same commit.**

The final settings order is fixed in M1; each later round only inserts its own pages at their final positions, and the assertion list stays "the final list minus the pages not built yet" — never reordered:

| # | Page | Added in |
| --- | --- | --- |
| 1–5 | Display / Output I SRT / Options / Performance / Decoders | already in 0.9 |
| 6 | PTZ | M4 |
| 7 | Data Sources | M4 |
| 8–10 | Recording / External Output / Audio | already in 0.9 |
| 11 | Audio DSP | M2 |
| 12 | Audio Output | already in 0.9 |
| 13 | Stream Targets | M3 |
| 14–20 | Web Controller / Tally Lights / Shortcuts / Activators / Scripting / Alerts / About | already in 0.9 |

Twenty pages at the end. After the M2 commit the assertion is 17, after M3 it is 18, after M4 it is 20.

---

## ✅ M1 · Title Effect and regional keying

### Goal

The `Effect` subtree in title packages goes from "discarded" to "rendered"; keying goes from whole-frame chroma keying to an optional region.

### Current state (verified)

- `visualChildren()` in `media/title_package.cpp` (around lines 710–724) explicitly discards `*.Fill`, `*.Stroke`, `*.Effects`, `*.Mask`, `Layer.Composition` and `Storyboard.Animations`. That is the mount point for `Effect`.
- The render path is `QPainter` → `QImage(Format_ARGB32_Premultiplied)` (around lines 1749–1757); **`QGraphicsEffect` has no effect on this path**, so the convolution has to be written by hand.
- The `Effect` types that actually appear in the corpus are only `Shadow` and `Skew`; `BlurAmount ∈ {3, 5, 9}`; `Angle` is a comma pair such as `"-30,0"`. There is **no `Glow`**, but switcher users expect one, so we implement one.
- `applyChromaKey()` in `media/chroma_key.cpp` (from line 104) compares normalized RGB chroma per pixel, with `threshold = 0.03 + similarity*0.0055` and `feather = 0.004 + smoothness*0.0022`.
- `providerParams()` in `media/compositor.cpp` (from line 21) filters out parameters prefixed `chroma` and `inputEffectParam()`; the comment says this is so that "adjusting parameters does not rebuild the capture device". **New region parameters must stay under the `chroma` prefix.**

### Decisions

**Effect subset**: `Blur`, `Shadow`, `Glow`, `Skew`. An unknown `Effect` type renders its children as-is and logs once — no error, no blank frame.

**Implementation**: hand-written separable convolution (a horizontal pass and a vertical pass), with `Format_ARGB32_Premultiplied` in and out. The premultiplied-alpha trap is handled head-on: divide colour by alpha before convolving and multiply back after, otherwise edges darken.

**Performance**: three layers of protection, applied in order.
1. Bounding box — only process the rectangle the children actually occupy plus the shadow/glow spread, never the full frame.
2. Radius downsampling — for `radius > 8`, shrink by `1/2^k`, convolve, then scale back up; the error stays within the visually acceptable range.
3. Static result cache — keyed by (Effect parameters, children layout hash, frame index that only changes when the children animate). A static title is computed once for the whole broadcast.

**Group-level Effect semantics**: flatten the group's children first, apply the Effect **inside the existing opacity / rotate / scale / reveal clipping**, then composite into the parent. This keeps the current animations and lets the Effect follow the group's transform.

**Regional keying**: three new parameters, all starting with `chroma`.
- `chromaRegionMode` = `full` / `rect` / `polygon`
- `chromaRegionRect` = normalized `x,y,w,h`
- `chromaRegionPoints` = a list of normalized points

Rect mode simply shrinks the per-pixel loop to the ROI; polygon mode rasterizes the shape into a 1-bit `Format_Mono` mask with `QPainterPath` **when the parameters change**, and each frame only looks the mask up rather than re-rendering the path.

### Files

New: `src/mixvera/ui/media/title_effects.{hpp,cpp}`, `src/mixvera/ui/media/chroma_region.{hpp,cpp}`, `src/mixvera/ui/title_effect_dialog.{hpp,cpp}`, `tests/media/test_title_effects.cpp`, `tests/media/test_chroma_region.cpp`.

Changed: `title_package.{hpp,cpp}`, `chroma_key.{hpp,cpp}`, `add_input_dialog.cpp` (add region-edit controls to the keying page; `detailsTabs_` has exactly two pages today, so this is purely additive), `CMakeLists.txt`, `tests/CMakeLists.txt`, translations, docs.

### Acceptance criteria

- A title package from the corpus containing `Blur` / `Shadow` / `Skew` renders within 5% mean per-pixel error of the reference PNG (the reference image is committed with the test data).
- `Glow` at 1080p, full-frame radius, costs < 4 ms per frame (Release, as a benchmark case in `mixvera_media_tests`).
- On a 64×64 composite with a rect or polygon region, pixels outside the region are **byte-for-byte unchanged** (the unit test compares `QImage::bits()` directly).
- Dragging the keying region parameters does not rebuild the capture device (extends the existing provider-parameter test).
- Over 300 consecutive frames of a static title, the Effect is computed once (counter assertion).

### Risks and fallbacks

- Dark edges from premultiplied alpha: fall back to a non-premultiplied `ARGB32` intermediate buffer for the whole Effect chain, at the cost of doubling memory.
- Glow overflowing the bounding box and clipping: fall back from a fixed 3× radius spread to one derived from the actual alpha distribution.
- Performance short of target: fall back to an LRU cache of Effect results (by parameters + layout) and label the title "uses a heavy effect" in the UI.

---

## ✅ M2 · Audio DSP and multiple buses

### Goal

One stereo bus becomes six buses A–F, each of which can be recorded or streamed independently; every input gets an EQ / gate / compressor / pan chain.

### Current state (verified)

- `mix()` in `media/audio_engine.cpp` is the single per-sample insertion point: it takes the minimum of each channel's `ready.size()/2`, caps at `kTickFrames * 4`, allocates `std::vector<float> bus(frames*2, 0)`, and accumulates each channel scaled by `dbToLinear(gain)`. **That is the mount point for DSP and multiple buses.**
- `openProgramFeed()` starts a loopback port with `QTcpServer` on `QHostAddress::LocalHost, 0`, and `closeProgramFeed()` flushes and disconnects — **a pattern multiple buses can copy directly**, becoming `openBusFeed(busId)`.
- `pan` and `mixerMask` in `core::AudioChannelState` are **seams that exist but are never consumed**. `mixerMask` has exactly six bits.
- One `QTimer` tick every 20 ms (`kTickMs = 20`, `kTickFrames = 960`), entirely on the UI thread.
- `resample()` (around line 212) and a variable frame count break filter-state continuity.

### Decisions

**Bus definition**: the six `mixerMask` bits are A–F. bit0 = the main bus (Master), bits 1–5 = AUX 1–5. Semantics:
- The main bus = the sum of every input routed to bit0 → main fader → limiter.
- AUX 1–5 = the sum of inputs routed to that bit, **post-fader, pre-main-fader**, each AUX with its own send level.
- Each bus gets its own `QTcpServer` loopback; on the ffmpeg side, several `-i tcp://127.0.0.1:PORT` inputs are read at once. Recording picks a bus in settings, defaulting to the main bus.

**Per-input chain** (fixed order): high-pass / low-pass → 4-band parametric EQ (biquads, transposed direct form II) → noise gate → compressor → equal-power pan (consuming the existing `pan`) → bus send.

**Main bus chain**: gain → peak limiting.

**Threading and granularity**: still on the UI thread, but switched to **block processing** — 960 frames at a time rather than a per-sample callback. So 20 ms is the **processing** granularity, not the parameter granularity. Every parameter change ramps within `kSmoothingMs = 20` using one-pole smoothing inside the block, eliminating zipper noise. The compressor's 1–10 ms attack / release uses a per-sample envelope, but **parameter changes are smoothed per block**. 0.9.1 does **not** do lookahead limiting (lookahead adds latency and breaks A/V sync); the limiter is a zero-latency feedback peak limiter, and that is stated in the settings page copy.

**State continuity**: biquad and envelope state live per input id inside the DSP object and are only `resetState()`-ed when the sample rate or channel count changes. A variable frame count no longer clears state.

**Metering**: every channel exposes pre-fader and post-fader peak and RMS; every bus has a peak meter. The existing `MixerPanel::setChannelLevels()` is extended rather than replaced.

### Files

New: `src/mixvera/ui/media/audio_dsp.{hpp,cpp}`, `src/mixvera/ui/audio_dsp_panel.{hpp,cpp}`, `tests/media/test_audio_dsp.cpp`, `tests/media/test_audio_bus.cpp`.

Changed: `audio_engine.{hpp,cpp}`, `core/domain_types.hpp` (bus state + comments defining the `mixerMask` bits), `mixer_panel.{hpp,cpp}` (per-channel DSP section + bus routing buttons), `settings_dialog.cpp` (+ Audio DSP page, final position 11), `app_settings.{hpp,cpp}` (`audio/dsp/*`, `audio/bus/*`), `project.{hpp,cpp}` (DSP parameter persistence, **staying readable as `version: 1`** — new fields simply default), `recorder.cpp` (bus selection), `main_window.cpp` (feed wiring), `tests/ui/test_new_services.cpp` (17 pages).

### Acceptance criteria

- Biquad magnitude response is within 0.5 dB of the bilinear-transform target at 1 kHz and 8 kHz.
- The noise gate opens within 5 ms; the compressor's ratio is within 0.5 dB over −40…0 dBFS.
- With a 1.5× step input, the limiter output never exceeds 0.0 dBFS (per-sample assertion).
- Routing test: an input routed only to AUX 2 appears in the AUX 2 feed and every other bus is all zeros.
- When recording selects AUX 2, the recording matches the AUX 2 feed.
- Over a 10-minute run with all six buses tapped at once, UI tick jitter p99 grows < 20% versus the 0.9 baseline.

### Risks and fallbacks

- Six buses all `publish()`-ing to sockets on the UI thread may slow the tick: fall back to moving each bus's socket writes onto a worker thread (with a drop policy); M2 leaves the interface ready for it.
- Parameter smoothing colliding with project loading (the first block jumps after a load): fall back to setting the smoothing target to the current value directly on load, with no ramp.
- Metering cost: fall back to approximating RMS from 64-frame sub-blocks, keeping the existing peak logic.

---

## ✅ M3 · Hardware encoding and multi-destination streaming

### Goal

From "one encoder, hard-coded parameters, no health" to "N independent targets, selectable hardware encoders, visible health, automatic reconnection".

### Current state (verified)

- `encoderArgument()` in `media/recorder.cpp` runs `-encoders` **synchronously on the startup path** with `waitForFinished(4000)`, checks only for `libx264`, and falls back to `mpeg4` on failure.
- `startStreaming()` (lines 202–259) **ignores** `options.bitrateKbps` and hard-codes `-c:v libx264 -tune zerolatency -b:v 4500k -maxrate 4500k -bufsize 9000k`.
- No `QProcess` signals are connected; there is no bitrate, dropped-frame or disconnect count.
- `AudioEngine::publish()` writes and flushes every feed socket on every tick and **silently skips** when `bytesToWrite() > kMaxSocketBacklog` — with multiple targets that is a latent per-target A/V drift source.

### Decisions

**Encoder probing**: add `EncoderProbe`, which runs `ffmpeg -hide_banner -encoders` once per process and caches the result set. Candidate order: `h264_nvenc`, `hevc_nvenc`, `h264_qsv`, `hevc_qsv`, `h264_amf`, `hevc_amf`, then `libx264`, then `mpeg4`.

**"Detected" ≠ "initializes"**: a missing driver, unsupported GPU or exhausted VRAM only fails at actual startup. So the startup flow is **probe → try → verify the first packet was written → degrade on failure → rebuild the process**, entirely async, with no `waitForFinished` on the UI thread. Degradation must be stated in the UI ("NVENC unavailable, degraded to libx264") — never silent.

**One `StreamOutput` per target**: each holds its own `QProcess`, its own scaled frame buffer and its own audio bus id. Video frames are grouped by (resolution, pixel format), and **each group is converted once**, shared within the group.

**Writes leave the UI thread**: each `StreamOutput` gets a worker thread plus a bounded frame queue (drop oldest, report the drop count). Backpressure replaces today's silent skip.

**Health**: connect `QProcess::errorOccurred` / `finished` / `stateChanged`. Per-target metrics: written fps, actual bitrate, dropped frames, reconnect count. While a target is enabled, a disconnect reconnects automatically with exponential backoff of 1 / 2 / 4 / 8 / 15 s, capped.

**Bitrate**: each target's `bitrateKbps` takes effect; the hard-coded 4500k is deleted. The UI offers low / medium / high / custom.

**The protocol × codec matrix** is enforced in the dialog: RTMP / SRT / UDP / RTP + H.264 allowed; RTSP + H.264 allowed; HEVC allowed over SRT / UDP / RTP, and over RTMP **only when enhanced RTMP is selected** (labelled best-effort).

### Files

New: `src/mixvera/ui/media/encoder_probe.{hpp,cpp}`, `src/mixvera/ui/media/stream_output.{hpp,cpp}`, `src/mixvera/ui/stream_targets_dialog.{hpp,cpp}`, `tests/media/test_encoder_probe.cpp`, `tests/media/test_stream_targets.cpp`.

Changed: `recorder.{hpp,cpp}` (argument building extracted, switched to multi-target), `settings_dialog.cpp` (+ Stream Targets page, final position 13), `app_settings.{hpp,cpp}` (`stream/targets/*`), `project.{hpp,cpp}`, `main_window.cpp`, `tests/ui/test_new_services.cpp` (18 pages).

### Acceptance criteria

- Two targets (1080p30 RTMP + 720p30 SRT) for 10 minutes: dropped frames < 0.1%, A/V drift between the two targets < 100 ms.
- UI tick jitter p99 grows < 10% versus the single-target baseline.
- Forcing a nonexistent encoder degrades to libx264 automatically, with one explicit notice in the UI.
- Pulling the network cable puts the target into reconnecting, the UI does not stall, and streaming resumes by itself; the reconnect count is visible.
- Changing the bitrate from 1500k to 8000k is followed by the actual bitrate (verified on the receiving side with ffprobe).

### Risks and fallbacks

- Frame ownership conflicts between worker threads and the existing `renderInput`: fall back to deep-copying one frame per thread (acceptable cost — 1080p BGRA is about 8 MB per frame).
- Poor hardware-encoder quality (NVENC's default preset is low): fall back to a per-encoder parameter mapping that never exposes raw ffmpeg arguments.
- Enhanced RTMP compatibility is uncertain: fall back to marking HEVC + RTMP unsupported in the matrix and greying it out in the UI.

---

## ✅ M4 · Stinger / PTZ / telestrator / data sources

### Goal

Add the four interactions live production asks for most, **without pulling in any vendor SDK**.

### Current state (verified)

- `TransitionKind` has only Cut / Fade / Wipe / Slide / Zoom / Fly / Cube — no Stinger.
- `TransitionState` has a single linear `position`; `TransitionService::release()` (in a 42-line file) decides completion with `position >= 0.5F` — **the Stinger cut point must not fight that threshold**.
- `MainWindow::tick()` (from line 1684) runs: `compositor->refresh(all)` → playlist advance → overlay auto-hide → **AUTO advance / take (the comment says this must happen before the bus is sampled)** → `renderInput(all, programInputId)`. The Stinger cut point has to land in this frame.
- Both decode paths drop alpha: `source_providers.cpp:1060` (MediaFileProvider) and `live_providers.cpp:263` (fixed `-pix_fmt bgra`) read into `Format_RGB32` at `:189`.
- `StageView` / `ProgramOutputWindow` are **paint-only** (`stage_view.cpp:83–91`): no mouse events, and no logic mapping window coordinates back to picture coordinates.
- Title binding today is the `titleText:` / `titleColor:` / `titleImage:` keys — there is **no `DataFlags` mechanism**.
- The context menu in `input_panel.cpp` (from line 536) already has submenus (Chroma Key, Title Controls), so PTZ / telestrator / data-source actions can copy that idiom.

### Decisions

**Stinger timing**: add `TransitionKind::Stinger` and `StingerSlot` (clip path, cut-point milliseconds, audio mode). Timing still uses the existing single `position`: `position = elapsed / totalMs`, and the cut happens when `position >= cutPoint`. `TransitionService::release()` gains a Stinger branch that uses the slot's cut point instead of 0.5. The cut itself calls `switcher_->take()` inside `tick()` before `renderInput()` — reusing the order AUTO already proves, **without adding a timer**.

**Alpha video**: the Stinger gets its own frame grabber with a separate `-pix_fmt rgba` branch; it reuses neither `MediaFileProvider` (drops alpha) nor `live_providers` (fixed bgra). Fallback: if the bundled ffmpeg cannot deliver alpha, luminance-key against black and warn once.

**PTZ**: 0.9.1 does **VISCA over IP** only (UDP 52381). No ONVIF, no vendor SDK, no serial VISCA. `ViscaClient` is an async `QUdpSocket` plus a command queue: only one command in flight, 1 s timeout, 3 retries, sequence echo handled. `PtzService` maps 8-way pan / zoom / focus / presets onto VISCA commands, and presets are stored in the project. The UI is an 8-way pad, a zoom rocker and six presets, plus an entry in the `input_panel.cpp` context menu, bindable through the existing shortcut system.

**Telestrator**: `Telestrator` keeps a list of strokes in normalized programme coordinates (freehand, line, arrow, rectangle, ellipse, text) with a fade timer. Input comes from `StageView` / `ProgramOutputWindow` — both need mouse press / move / release plus a mapping that converts window coordinates back to picture coordinates (cancelling the letterbox). Annotation draws **above** the overlays (it is a note on the final picture) but does **not** enter MultiCorder's clean `renderInput` path; a per-target "include annotation" switch is left for a later version and listed under "out of scope".

**Data sources**: `DataSourceService` polls a local file / an HTTP GET / a manual literal on a timer and produces named values; titles bind to them through the **existing `titleText:` keys** using `{{name}}` placeholders, with no `DataFlags` mechanism introduced. The minimum interval is 250 ms; on error the last good value is kept and an "expired" marker shown.

### Files

New: `media/stinger_transition.{hpp,cpp}`, `media/telestrator.{hpp,cpp}`, `media/visca_client.{hpp,cpp}`, `services/ptz_service.{hpp,cpp}`, `services/data_source_service.{hpp,cpp}`, `ui/ptz_dialog.{hpp,cpp}`, `ui/data_source_dialog.{hpp,cpp}`, `ui/telestrator_toolbar.{hpp,cpp}`, plus 4 test files.

Changed: `domain_types.hpp` (`TransitionKind::Stinger` + `StingerSlot`), `transition_service.cpp` (cut-point branch), `compositor.cpp`, `stage_view.cpp`, `main_window.cpp`, `input_panel.cpp`, `add_input_dialog.cpp`, `settings_dialog.cpp` (+ PTZ, + Data Sources, final positions 6 and 7), `app_settings.*`, `project.*`, `tests/ui/test_new_services.cpp` (20 pages).

### Acceptance criteria

- The Stinger cut lands within one frame of the cut point at 25 / 30 / 50 / 60 fps (frame-index assertion).
- A 1080p30 alpha Stinger plays without tearing (600 consecutive frames, checking the alpha channel is not binarized).
- The PTZ pad sustaining ≤ 30 commands/s does not stall the UI (tick jitter p99 does not degrade), and the camera recovers automatically after a power cycle.
- Annotation strokes stay in place when programme and preview are swapped; they are cleared after a transition.
- A title bound to `{{temp}}` updates within one polling interval; a 404 keeps the previous value and shows the expired marker.

### Risks and fallbacks

- The cut point conflicting with `release()`'s 0.5 threshold and taking early: fall back to completion being signalled by the Stinger itself once the cut point passes, with `release()` only releasing.
- Mouse events conflicting with the stage view's existing click-to-select: fall back to the telestrator taking the mouse exclusively while the tool is active, restoring the previous behaviour when the toolbar closes.
- VISCA implementations differ (sequence echo, byte order): fall back to a per-device "compatibility mode" switch that drops to sequence-less commands on failure.

---

## Per-round commit and acceptance gate

One commit per milestone, and everything below holds before committing:

1. All 15 test targets green (`mixvera_core_tests`, `mixvera_project_tests`, `mixvera_ui_smoke_tests`, `mixvera_new_services_tests`, `mixvera_media_tests`, plus the ten area targets added in 0.9.1).
2. `scripts/package.ps1` still produces the portable package, and the **stripped-PATH smoke test passes** (this is the DLL problem 0.9 fixed; it must not regress).
3. Every new UI string goes through `tr()` and has a zh_CN translation.
4. Docs are updated in the same commit, in bilingual pairs: `CHANGELOG.md` + `.en.md` (fixing the stale "known limitations" while adding the entry), the boundaries section of `docs/DESIGN.md` + `.en.md`, and `docs/UI-SPEC.md` + `.en.md` (when one of its "deliberately not done" items is overturned).
5. Any round that introduces a worker thread (M2's possible fallback, M3's definite one) also updates the thread-model section of `docs/ARCHITECTURE.md` + `.en.md`.

## Explicitly out of scope for 0.9.1

Written here so it does not end up on screen:

- ONVIF, vendor PTZ SDKs, serial VISCA.
- Lookahead limiting, true peak, EBU R128 loudness.
- HEVC over plain RTMP (best-effort only under enhanced RTMP).
- A full `Layer.Composition` / `Storyboard.Animations` animation engine for title packaging; 0.9.1 does static `Effect` subtrees plus the existing reveal clipping.
- Pre-fader AUX sends, and a monitor mix with independent processing.
- Buses beyond A–F, and per-bus EQ / compression.
- A per-target "include annotation" switch for MultiCorder.

## Wrap-up (done)

`CMakeLists.txt` reads `0.9.1`; the version headings in `docs/DESIGN.md`, `docs/UI-SPEC.md` and `docs/ARCHITECTURE.md` were updated in both languages; the README's opening capability list was rewritten for 0.9.1; `CHANGELOG.md` / `CHANGELOG.en.md` gained a 0.9.1 section; every document now opens with a `简体中文 ｜ English` switch, and the screenshots have English twins. Reverse-engineering records stay in `build/analysis/` and never enter the repository.
