# Mixvera design notes (0.9.1)

[简体中文](DESIGN.md) ｜ **English**

This document records the design rationale and implementation conventions behind the 0.9.1 interface, themes, mixer, settings dialog and input/output backends, along with the overlays, transitions, titles, portrait canvas, keying, captions and title packages of 0.5–0.6, the display modes, new inputs, input effects, PlayList, output windows, presets and shortcuts of 0.7, the stream / NDI / DVD / Instant Replay / PowerPoint / Virtual Set / browser inputs, MultiCorder, web controller, tally, scripting, activators and alerts of 0.8, the 0.9 mix bus with audio in outputs, and the six-bus DSP, Stinger, PTZ, telestrator, data sources, hardware encoding, multi-target streaming and title Effect / region keying of 0.9.1. The interface record for colours and control semantics lives in [UI-SPEC.en.md](UI-SPEC.en.md).

One rule covers everything: **the interface follows the conventions of professional production software for layout and colour values, and copies no proprietary code, icons, fonts or assets.**

## Design goals

1. **Usable live.** The high-frequency controls (cut, auto, faders, mute) sit on the first screen within one hand's reach, and the status colours (preview orange, program green, record red) stay the same in every theme.
2. **Professional density, not decorative density.** The main window holds only the few controls used constantly; everything configurable lives in the settings dialog.
3. **Everything themed.** No stray colour literals in the interface: every painted control and every QSS rule reads the same token set, and the three themes share one stylesheet template.
4. **Honest.** The interface only shows data that actually exists. Meters follow the real mix output, and when the bus has no EQ or limiting the settings page says so outright.

## Theme system

### Structure

```
theme::Palette (47 tokens + 3 icon URLs)
        │
        ├─ theme::styleSheet(id)   ← {{token}} templates in theme_stylesheet.hpp
        └─ custom-painted controls (stage_view / mixer LevelMeter / ThemePreview)
```

- `ThemeId` has three values: `Charcoal` (default: charcoal surfaces with an orange control accent), `Yami` (blue-grey surfaces with a blue accent) and `Daylight` (light, high contrast, for bright control rooms).
- `theme_stylesheet.hpp` holds one complete QSS with colours and icons written as `{{window}}`, `{{accent}}`, `{{chevronDown}}` and friends; `theme::styleSheet(id)` substitutes the values for the chosen theme in one pass.
- Custom-painted controls use no literals either: the monitor background and the preview/program title bars in `stage_view.cpp`, the meter gradient in `mixer_panel.cpp` and the theme thumbnails in `settings_dialog.cpp` all call `theme::palette()`.

### Key tokens

| Token | Charcoal | Yami | Daylight | Used for |
| --- | --- | --- | --- | --- |
| `window` | `#1E2328` | `#13141A` | `#EEF1F5` | Main window background |
| `surface` | `#262C33` | `#1D1F26` | `#F7F9FB` | Panels, cards |
| `raised` | `#333B44` | `#272A33` | `#DCE3EB` | Buttons, input strip background |
| `field` | `#1A1F24` | `#101116` | `#FFFFFF` | Line edits, combo boxes |
| `monitor` | `#0B0D12` | `#08090C` | `#0B0D12` | Monitor background (near-black in all three themes) |
| `border` / `borderStrong` | `#3E4853` / `#4A5561` | `#323540` / `#3C404D` | `#C7D0DB` / `#AEB9C6` | Outlines; `borderStrong` for parts that need a clear edge, such as fader grooves |
| `text` / `textMuted` | `#E7EAED` / `#8E98A3` | `#E1E1E1` / `#969696` | `#1B2430` / `#5F6C7B` | Body text / secondary notes |
| `accent` / `accentHover` | `#FF8C00` / `#FFB45C` | `#284CB8` / `#476BD7` | `#C2410C` / `#EA580C` | Primary buttons, selection, focus |
| `preview` | `#FF8C00` | `#F59E0B` | `#C2410C` | Preview title bar and PVW state |
| `program` | `#006400` | `#15803D` | `#15803D` | Program title bar and PGM state |
| `danger` | `#C01C37` | `#C01C37` | `#B91C1C` | Recording, ON AIR, destructive actions |
| `meterLow/Mid/High/Peak` | `#25A231` / `#37D247` / `#E5AF24` / `#C01C37` | same | `#16A34A` / `#22C55E` / `#D97706` / `#DC2626` | Meter segments |
| `onAccent` / `onPreview` / `onProgram` | `#14181C` / `#14181C` / `#FFFFFF` | `#FFFFFF` / `#14181C` / `#FFFFFF` | `#FFFFFF` ×3 | Text on the accent colours; orange backgrounds take dark text in the dark themes and white text in the light one |

Yami's `#13141A`, `#1D1F26`, `#272A33`, `#284CB8`, `#C01C37`, `#37D247` and `#E5AF24` are the blue-grey theme's three surface levels and accents. Charcoal's window, transition panel and signal colours follow the dark conventions common to professional production software (see the layout and colour sections of UI-SPEC).

### Icons

Check boxes and the drop-down / spin arrows each have a dark version (`check.svg`, `chevron-down.svg`, `chevron-up.svg`, used by Charcoal) and a light version (`*-light.svg`, used by Yami and Daylight), pointed at `:/icons/…` by `Palette::checkIcon` / `chevronDown` / `chevronUp`. The icons are drawn as SVG here; no third-party asset is used.

### Resolution order

1. `main.cpp` reads `--theme`, then the `MIXVERA_THEME` environment variable, and writes the `mixvera/theme` property on `qApp` (it may be empty).
2. `MainWindow` reads that property when it is constructed, falls back to the `ui/theme` QSettings key and then to Charcoal.
3. `applyTheme(id)` calls `theme::setTheme` and `setStyleSheet(theme::styleSheet(id))`; the settings dialog previews a theme live and restores the previous one on cancel.
4. Accepting the settings writes `ui/theme` back and immediately restyles the main window and the output canvas.

Key aliases: `daylight` and `light` are equivalent; anything else falls back to Charcoal.

## Main window layout

1600×960 by default, 1280×760 minimum.

| Region | Size | Contents |
| --- | --- | --- |
| Top bar | 44 high | Brand, preset shortcuts (new / open / save as / recent), project name, scene and mixer toggles, settings / full screen, REC and STREAM pills |
| Scene / source column | 220–320 wide, collapsible | Scene list plus layer list (visibility, move up/down, remove) |
| Preview monitor | flexible | Orange `PREVIEW` title bar |
| Transition column | fixed 164 | Quick Play / Cut / Auto / Fade / Merge / Wipe / Cube Zoom / Zoom / Fly / FTB / four transition slots / horizontal T-BAR / MIX readout / duration |
| Program monitor | flexible | Green `PROGRAM` title bar |
| Mixer | 280–520 wide, collapsible | See the next section |
| Input strip | fixed 246 high | 208×190 cards: thumbnail, number, name, close / quick play / cut / loop, overlays 1–4 / audio / properties; category filter and search |
| Action bar | fixed 58 high | Add input, record, external output, stream, multicorder, playlist, overlay, snapshot; overlays 1–4 and preview overlay on the right |

The gap between monitors is 6 px, symmetric within the row; the preview and program title bars use the signal colours and their text uses `onPreview` / `onProgram` for contrast.

## Mixer

The channel strip model (name → fader → level/value → mute/monitor) is laid out as vertical strips. The panel header holds the `AUDIO MIXER` title, the current audio device pill (elided to 176 px when long) and the SOLO count pill.

Each channel (74 px wide):

1. A two-digit number (`01`, `02`, … in input order, audio inputs only)
2. The input name, elided to 64 px (the full name is in the tooltip)
3. The current gain in dB (`-60` … `+12`, shown as `0.0` at unity)
4. A vertical `QSlider#channelFader`, -60…+12 dB, double-click to reset to 0 dB
5. Two 28×20 toggles, `M` / `S` (mute / solo)

The master strip (fixed 96 px wide): the `MASTER` title, a meter with 0 / -6 / -12 / -24 / -48 marks and a peak-hold line, a dB readout, the master fader (-60…+12 dB, double-click to reset), `M` mute and a `PGM` label. The meter body is gradient-segmented by level (green → yellow → red) and the marks use `textMuted`.

Since 0.9 each channel also carries a 48 px peak meter between the name and the dB value, sharing `LevelMeter` and the same ballistics as the master.

0.9.1 adds three things below the strip, all inside the existing 74 px channel width:

- **A DSP button**: opens that channel's DSP editor (`AudioDspPanel`). The button stays lit while the chain is enabled. The editor only edits a copy and writes it back on OK.
- **A PGM / AUX routing row**: six small buttons, `PGM` and `1`–`5`, one per `mixerMask` bit. The pressed bits decide which buses the input feeds; any combination is allowed, including "AUX 2 only, not PGM".
- **The AUX send rack**: five fixed columns to the right of the master strip, each with a send level, a mute and its own peak meter. The label states "post-fader, pre master fader".

The panel footer reads: the programme mix sums every audible input and records it with the video, and AUX 1–5 carry the inputs routed to them post-fader and pre master fader.

Data flow: `AudioService` keeps gain / mute / solo per input channel and `MixerPanel` only emits `gainChanged` / `muteChanged` / `soloChanged` / `masterGainChanged` / `masterMuteChanged`; `MainWindow` writes gain and mute back to `InputDescriptor` (persisted with the project) and calls the service, while solo exists only as a monitoring state. Master gain and mute go to `AppSettings`. While anything is soloed the non-soloed strips dim (`channelStrip[dimmed="true"]`) and the header shows a `SOLO n` pill.

Real levels come from `AudioEngine::masterLevelDb()` and `channelLevels()`, updated on every 20 ms mix tick with a 150 ms peak hold and a 6 dB per-tick fall; with no audible input they read `-∞` rather than animating a fake level.

## Settings dialog

1000×660, 880×560 minimum. A 178 px navigation column on the left, a `QStackedWidget` on the right, the version at the left of the footer and the primary "OK" and secondary "Cancel" buttons at the right end (their position does not follow the platform).

| Page | Contents |
| --- | --- |
| Display | Three theme cards (with live thumbnails and notes), bus colour preview, follow-system-language / Simplified Chinese / English, restore last session at start-up |
| Output / I / SRT | Display mode (landscape / portrait), canvas presets, width × height, frame rate, aspect ratio, output size, RTMP / SRT server and stream key |
| Options | Input defaults (alpha / interlaced / add to scene / send to preview) plus notes on PlayList and MultiCorder |
| Performance / Decoders | Preview and thumbnail frame rates; ffmpeg hardware acceleration (auto / software / D3D11VA / CUDA / DXVA2 / QSV), ffmpeg path and NDI runtime status |
| PTZ | VISCA-over-IP camera address and port, current status, "Open PTZ Controls…"; the preset note (Shift-click stores, click recalls) |
| Data Sources | The named-value list and an "Edit Data Sources…" entry; notes on `{{name}}` binding and on a failed fetch keeping the last value and flagging it stale |
| Audio DSP | The chain order and the behaviour of each stage, gate and compressor notes, the six-bus rules and the recording-source bus selector |
| Audio output | Meter input device, monitoring output device, monitoring switch and level; the PROGRAMME BUS card: master gain, master mute, whether the mix goes into recordings and streams |
| Web controller / Tally | HTTP port, LAN, token and remote URL; UDP / TCP / serial tally, baud rate and a test message |
| Activators / Scripting / Alerts | Rule table; JavaScript editor, run and example; alert text, duration, layer (1–4), colour and a test |
| Recording | Recording directory, container (MP4 / MKV), bitrate and fragmented MP4 (the last two under advanced settings) |
| Stream Targets | The destination list and an "Edit Stream Targets…" entry; the protocol × codec matrix and the encoder-downgrade note |
| External output | Target display, always on top, hide cursor |
| Audio | Input device, sample format, monitoring notes and current limits |
| Shortcuts | Editable action table, find by key, restore defaults; duplicate bindings are detected before `OK` |
| About | Version, Qt, compiler, platform, project home, licence, design reference |

The footer shows the version and Import… / Export… / Defaults on the left, a status hint in the middle, and "Show advanced settings" with the primary and secondary buttons on the right. Import and export use JSON and cover theme, language, canvas, recording, external output, streaming, shortcuts and `AppSettings` (input defaults, performance, decoders, audio, web, tally, activators, scripting, alerts).

Interaction conventions:

- Theme cards preview on selection: the dialog emits `themePreviewRequested` and the main window applies it at once; cancelling restores the theme in effect on entry.
- The language is written to `ui/language` only on accept and takes effect on the next start; the stored value is the current selection, and empty means follow the system.
- "Follow system language" is a real setting: when the language is empty at start-up, `QLocale::system().language() == QLocale::Chinese` decides whether `zh_CN` is loaded.
- "Restore last session at start-up" writes `ui/restoreSession`; when off, `MainWindow` no longer restores `project.json`.

## Language and translation

- Every `tr()` context must be `mixvera::ui::<class>` (Qt looks the context up by namespace plus class at run time).
- Theme names and descriptions live in `theme.cpp`, which is not a `QObject`, so they use `QCoreApplication::translate("Theme", "…")` with literals so lupdate can extract them.
- 966 strings as of 0.8; the `.ts` files are complete, the `.qm` is embedded through `translations.qrc` and nothing extra ships with the release.
- Terminology follows the standard Chinese wording of professional production software: cut / fade / wipe / stream / record / mixer.

## Screenshots and the acceptance command line

Every interface state can be reproduced from the command line, which is also how screenshots and regression checks are taken:

| Argument | Effect |
| --- | --- |
| `--theme charcoal\|yami\|daylight` | Choose the theme (same as `MIXVERA_THEME`) |
| `--lang zh_CN\|en` | Choose the language (same as `MIXVERA_LANG`) |
| `--canvas WxH` | Override the canvas size at start-up (e.g. `1080x1920`) |
| `--mode landscape\|portrait` | Switch canvas orientation at start-up (keeping the long and short edges) |
| `--show-mixer` | Start with the mixer expanded |
| `--no-restore` | Ignore the last session and use the default project |
| `--screenshot <path>` | Save a main-window screenshot after a delay and exit |
| `--settings-screenshot <path>` | Open the settings dialog, screenshot it and exit |
| `--settings-page N` | With the previous flag, select navigation page N (0-based) |
| `--add-input-screenshot <path>` | Open Input Select, screenshot it and exit |
| `--add-input-category N` | With the previous flag, select input type N (0-based) |
| `--add-input-details N` | With the previous flag, select detail tab N (0 = chroma key, 1 = input effects) |
| `--screenshot-delay <ms>` | Delay before the screenshot (1500 by default) |

`tests/ui/test_ui_smoke.cpp` covers the themes: all three stylesheets are non-empty, carry no leftover `{{token}}`, differ from each other, alias correctly, and the main window's stylesheet really contains the light background when `mixvera/theme=daylight`.

## Theme, mixer and settings mapping (0.4 increment)

| Design point | Basis | Where |
| --- | --- | --- |
| Three themes, blue and orange accents | The dark-interface conventions of professional production software | `theme.cpp` |
| Light high-contrast theme | The light-theme category of light background, dark text and a dark accent | `Daylight` in `theme.cpp` |
| Channel strip: name / fader / meter / mute | The common semantics of a mixer channel strip | `mixer_panel.cpp` |
| Vertical strips with numeric scale | The vertical mixer form | Same |
| Category navigation on the left of settings | The "general / video / audio / output / shortcuts / about" categories | `settings_dialog.cpp` |
| Live theme preview | The usual live preview of appearance settings | `SettingsDialog::themePreviewRequested` |
| Rare controls in settings, frequent ones in the main window | Layering frequent actions and configuration | Main window / settings information hierarchy |

## 0.5 increment: overlays, transitions and titles

The 0.5 scope follows the general downstream-key and title-control semantics of production software; no third-party visual element is introduced.

| Design point | Basis | Where |
| --- | --- | --- |
| Four downstream overlay layers, after the transition and before FTB | Downstream keyer bus semantics | `OverlayLayer`, `Compositor::applyOverlays`, footer OVERLAY 1–4 |
| Preview overlay switch | Preview overlay semantics | Footer `PVW OVL` check box |
| Any input per layer, independent switches | Overlay channel semantics | Footer buttons (click toggles, right-click changes input) and the input strip's overlay submenu |
| Fly / Cube transitions | 3D motion transitions | `TransitionKind`, `Compositor::mix`, the 2×3 grid in the transition column |
| Title presets: full screen / lower third / countdown / scoreboard | Title control semantics | Four `TitleProvider` drawings, the title page of `AddInputDialog` |
| Countdown start / pause / reset | Timer control | Input strip "Title control" submenu; the running parameters (end/remaining/paused) persist with the project |
| Score increment / decrement | Score control | The same submenu ("home/away score ±1") |
| Snapshot (program output including overlays and FTB) | Program snapshot | Footer "Snapshot" button, Output menu, `Ctrl+Shift+P` |

The overlay pixel path is deliberately simple: preview and program are each rendered, the transition mixes them, layers 1→4 are then drawn over the full canvas with `drawCover`, and FTB comes last. Recording and streaming receive exactly this chain.

## 0.6 increment: portrait canvas, keying and captions

All three 0.6 features hook into the existing pipeline; no new window, dependency or proprietary format was added.

### Canvas orientation

- `Project::canvas` is the only size source; `MainWindow::setCanvasSize(width, height, persist)` clamps it (width 320–7680, height 180–4320), writes it back, notifies the `Compositor`, refreshes the monitors and saves as needed.
- `Compositor::sync()` pushes the canvas size to every provider through `SourceProvider::setCanvasSize(QSize)` whenever inputs change; titles compute `unit = canvas width / 1280` from it, so fonts, padding, cards and scroll speed all scale with the canvas.
- "View → Portrait canvas" does not hard-code 1080×1920; it swaps the current project's long and short edges, so a 720p project becomes 720×1280 and choosing it again restores landscape.
- Recording, streaming and snapshots consume the compositor output directly, so the output size follows the canvas. The video page of `SettingsDialog` and `--canvas` are the two entry points; `--canvas` only overrides the current run and does not save, though the session save on exit still records the current canvas in `project.json`.

### Blue / green keying

The parameters live in `InputDescriptor::params` and serialise with the project:

| Parameter | Meaning | Default |
| --- | --- | --- |
| `chromaEnabled` | Whether keying is on | Off |
| `chromaColor` | Key colour; presets green `#00ff00` and blue `#0000ff`, or any colour | Green |
| `chromaSimilarity` | Key tolerance, 0–100 | 35 |
| `chromaSmoothness` | Edge feather, 0–100 | 18 |
| `chromaSpill` | Spill suppression, 0–100 | 60 |

- Supported on screen, window, camera, image and video inputs; titles, colour, test patterns and scenes do not show the keying entry.
- `Compositor::refresh()` calls `applyChromaKey()` after caching the frame. The algorithm compares normalised RGB chroma rather than raw Cb/Cr: a dark green screen has the same chroma as a bright one, so folds and shadows key out together.
  - `threshold = 0.03 + similarity × 0.0055`; pixels within the threshold drop to alpha zero.
  - `feather = 0.004 + smoothness × 0.0022`; smoothstep blends between the threshold and threshold + feather.
  - For green or blue keys the `spill` value pushes the main channel down towards the maximum of the other two, removing spill on hair and shoulders.
- The output is premultiplied ARGB, so scenes, overlays and transitions can still composite it with `QPainter` directly.
- `Compositor::providerParams()` strips every `chroma*` key: tuning the key never rebuilds a camera or capture provider and the picture never blinks.

### Caption bar and ticker

`TitleProvider` gained the `caption` and `ticker` styles:

- **Caption bar**: a full-width translucent plate in the bottom safe area (`max(36 × unit, 4.5 % of canvas height)`) with centred, wrapped white text and an accent line under the plate; nothing is drawn when the text is empty.
- **Ticker**: an `84 × unit` bar at the bottom, taking `text` first and the current preset line when that is empty; it enters from the right edge and moves left at `tickerSpeed` pixels per second, looping seamlessly with `fmod`, with an accent line along the top.
- `captions` holds the multi-line preset text, `captionIndex` points at the current line and `text` is what is actually rendered. The input strip's "Next / Previous line" wraps modulo the line count and writes both `captionIndex` and `text`; "Set caption text…" edits `text` directly and `captionClear` empties it.
- Style, text, current line and scroll speed all persist with the project; in portrait the captions wrap to the canvas width instead of being cropped by the landscape workspace.

## 0.6 increment (continued): title packages and display modes

The 0.6 interface adds only three things: the "Title package" style and element editor in Add Input, the title preset menu in the input strip's context menu, and the display mode in Settings → Video. Everything else lives in the rendering layer.

### Display mode

- The first row of the canvas card in Settings → Video is `Display mode` (object name `canvasMode`, values `landscape` / `portrait`), followed by the preset, resolution and frame rate.
- The three controls constrain each other: choosing a portrait preset switches the mode to portrait; editing width or height by hand writes the mode back from `height > width`; a square canvas has no orientation, so switching modes expands the other edge at 16:9 (1080×1080 → 1080×1920 portrait, or 1920×1080 landscape).
- The main window's View menu offers mutually exclusive "Landscape mode / Portrait mode" actions (`landscapeAction` / `portraitAction`) writing the same `Project::canvas` as settings and `--mode`.
- `--mode landscape|portrait` only overrides the canvas for the current run and does not write QSettings; the session save on exit still records the current canvas, exactly like `--canvas`.

### Title packages

`TitlePackage` is a read-only model: `load()` parses once and `render(canvas, …)` rasterises per frame at any canvas size.

- **Formats**: `.gtzip` (`document.xml` + `resources.xml` inside a zip) is opened by a built-in read-only ZIP reader (stored or deflated, rejecting encryption and Zip64, 64 MB / 2048 entries per package); loose `.xaml` package documents and uncompressed package directories read `document.xml` directly, with images resolved relative to the document directory. A UTF-8 BOM that disagrees with the XML declaration is still parsed as UTF-8.
- **Scaling**: the document is contained to the canvas, then a 3412×1920 artboard (common in portrait templates) is fitted by height and centred — on a 1080×1920 portrait canvas that takes exactly the middle 1080-wide region.
- **Elements**: `Composition` / `Layer` containers draw recursively; `Rectangle` (rounded corners / stroke), `Ellipse`, `Triangle`, `RightTriangle`, `TextBlock`, `Image`, `Ticker`, `QRCode`. Containers and leaves both apply `Opacity`, `Visible`, `Transform Rotate` and the animation state.
- **Brushes**: an empty `Brush Type` is inferred from the children (`Bitmap` child → bitmap, `Stops` / `StartPoint` → linear gradient); a missing `Color` means transparent; colour stops are stably sorted by `Position`.
- **Animation**: the `Storyboard` splits by `Type` into entrance (empty), `TransitionOut`, `DataChangeIn` and `DataChangeOut`, with a default `Duration` of 0.5 s. `animationFor()` reduces Fade / Fly / Reveal / Expand / ZoomFade / Zoom / Bounce / Rotate to `AnimationState{opacity, offset, scale, rotation, reveal, revealDirection, scaleAnchor}`, applied uniformly by `drawNode`.
- **Clocks**: `titlePackageClockText()` evaluates `{0:...}`; `ClockParts` parses .NET custom formats (`H/h` in both cases, `m`, `s`, `f/F`, `t/tt`, `d/M/y`, quoting, escapes, `%`); countdowns use the segment after `|`, and an empty `tt` drops the space before it.
- **QR codes**: `qr_encoder.cpp` implements byte-mode encoding on its own (ECC M, versions 1–10, Reed-Solomon over GF(256), format/version BCH, eight-mask penalty selection); rendering uses a four-module quiet zone and black modules, with a red placeholder for empty content.
- **Presets**: the input parameters `titlePreset:<n>:label` and `titlePreset:<n>:<fullKey>` snapshot every `titleText:` / `titleColor:` / `titleImage:` override; "Next / Previous" cycles the existing slots, and applying erases the current element overrides first, writes the preset and records `titlePresetChanged`. The provider uses that timestamp to choose `DataChangeIn` and compute `dataChangeSeconds`.
- **In-place updates**: `TitleProvider::update()` rejects style and package path changes; every other parameter is replayed while `packageClock_`, `tickerClock_` and `presetChangedMs_` are preserved. `Compositor::sync()` can therefore skip a rebuild on text / colour / image / preset changes, so tickers and entrance animations do not restart.

## 0.7 increment: local production features

The 0.7 interface changes are concentrated in the main workspace, the transition column, the input strip, Input Select, the settings categories and the shortcuts.

### Main workspace and transition column

- The top bar shrinks to 44 px: brand and preset shortcuts on the left, then the project name and the scene / mixer toggles; settings, full screen and the REC / STREAM pills on the right. Rare file commands move into the menu, leaving only frequent entry points in the bar.
- The transition column is 164 px wide and stacks vertically: Quick Play, Cut, Auto, the current transition (Fade / Merge / Wipe / CubeZoom) with compact Zoom / Fly, FTB, the four transition slots, the horizontal T-Bar, the MIX readout and the duration. `Quick Play` calls `Compositor::restart()` and only resets the preview input's playback position.
- AUTO's completion check runs before the sampling bus; at 100 % it calls `take()` and resets the position immediately, so the final frame renders as the new program and the old picture never flashes back.
- Input cards are 208×190: a 198×104 thumbnail, then close / quick play / cut / loop on the first row and overlays 1–4 / audio / properties on the second. The overlay buttons light up from `Project::overlays`, and loop / mute write back to the input parameters.
- The footer order follows the production workflow: add input, record, external output, stream, multicorder, playlist, overlay, snapshot; overlays 1–4 and the preview overlay switch stay on the right.

### Input Select

- A 184 px type list on the left, the settings page on the right and the "Chroma key / Input effects" tabs at the bottom; all 21 categories are available from 0.8 and "OK" is only disabled while a required field is empty.
- The video page supports recent files (QSettings `inputs/recentFiles`, up to 12), alpha, interlaced, a count of 1–99 and a clear action; the count is honoured by `MainWindow::onAddInput()` batch creation, which gives every copy a unique id and a name that avoids existing ones.
- The categories cover video, camera, screen / window capture, image, photos, image sequence, video playlist, video delay, title, colour, test pattern, DVD, NDI, stream / SRT, instant replay, PowerPoint, virtual set, web browser, video call and Zoom; the last nine gained real backends in 0.8.
- The chroma key page is only enabled on supported inputs; titles and other unsupported types switch to Input Effects automatically. Input effects are grouped by row: Position, Crop, Border, Colour, Category, with compact `QSpinBox` values.
- Effects belong to the input, not the scene item: the same input keeps one set of effects across scenes, while the scene item's `x/y/width/height/opacity` still governs in-scene layout. The properties dialog reuses Input Select with the type and count locked.

### Footer, Output and View

- The footer gains `PlayList` and `External` buttons: the first opens the playlist, the second toggles the second screen; the `External` tooltip names `Ctrl+E`.
- The Output menu gains Recording Information, External Output (checkable), PlayList (`Ctrl+L`), PlayList Next / Previous / Stop and Overlay Settings.
- The View menu gains a MultiView checkable item; the action unchecks itself when the window closes.
- Per-layer overlay settings use one dialog with a layer combo instead of four duplicate pages; PIP geometry is 0–100 % of the canvas and auto-hide is in seconds, with 0 meaning until switched off manually.

### Presets and shortcuts

- The File menu is ordered by frequency: New / Open / Save / Save As → Open Recent / Open Last Preset / Set Preset Folder → Settings → Exit. Recent presets show the file name, the full path on hover, and are trimmed past 10.
- The save state shows in the title bar: `*` appears only for a named preset with unsaved changes; unnamed projects still write the session file and close without asking. Close / new / open all go through the three-way `maybeSavePreset()`.
- The shortcuts page became a `QTableWidget` + `QKeySequenceEdit` instead of a read-only table: one row per action, a find-by-key box at the top that selects the matching row, and restore-defaults at the bottom. Conflict detection runs in `accept()` and names both actions before refusing to close.
- Shortcut ids are stable (`project.save`, `switch.cut`, `output.external`, …) and the QSettings key is `shortcuts/<id>`; menu text and settings labels are kept separate so menus keep their `&` mnemonics.

### Output windows

- External Output is a frameless full-screen window that does not steal the main window's menu or shortcuts; Esc only closes the output window. The screen choice persists in Settings → Output, where `Auto` prefers the second display and falls back to the primary on a single-screen machine.
- MultiView is fixed as two large Program / Preview frames on top and a four-column grid below; without a signal it draws "No signal", and it does not refresh while hidden.

## 0.8 increment: completing inputs, outputs and control

The 0.8 goal was not another placeholder layer but to connect every entry 0.7 had marked "not implemented" to a working backend, still preferring existing Qt / ffmpeg / Win32 capabilities, adding no vendor SDKs and copying no closed-source runtime.

### Input sources

- **ffmpeg-based**: stream / SRT and DVD share `FfmpegVideoProvider`. The arguments build a `scale / pad / fps` filter chain first and output `rawvideo bgra`; `url` and `file` are only ever ffmpeg arguments and never pass through a shell. Reconnection is controlled by the `loop` parameter, and decoder acceleration comes from `AppSettings::decoderHwAccel` mapped to `-hwaccel`.
- **NDI**: `ndi_runtime` resolves the stable C ABI of NDI 5/6 with `QLibrary`, so no SDK headers or DLLs are committed. The search order is `MIXVERA_NDI_RUNTIME`, `NDI_RUNTIME_DIR` and the standard NDI Runtime install path, and only `Processing.NDI.Lib.x64.dll` is loaded. Receivers prefer BGRA / BGRX and convert UYVY on the CPU with BT.601.
- **Instant Replay**: `programReplayBuffer()` is a process-wide singleton; the main window compresses the program frame to JPEG (10 fps, 960×540, quality 76) on each tick. `ReplayProvider` only reads the snapshot and plays it at the chosen speed / loop, instead of keeping a second history that would double memory with several inputs.
- **PowerPoint**: `QProcess` runs PowerShell and COM `Presentation.Export(folder, "PNG", 1920, 1080)`, and the PNGs are read at the slide interval once the export finishes. The export runs in a background process and the UI thread only polls the result; without Office the input card shows an error and the main window keeps running.
- **Virtual set**: `VirtualSetProvider` does camera capture, chroma keying and background compositing internally, so the `Compositor` skips a second key for that kind; the background image and presenter scale are provider parameters.
- **Browser / video call / Zoom**: Edge is started with `--app=<url>` in its own window, the window handle is found through the process tree and the client area is grabbed with `PrintWindow(PW_CLIENTONLY | PW_RENDERFULLCONTENT)`. This is window capture rather than CEF embedding, so it needs no Qt WebEngine and adds nothing to the installer; the cost is that the window must stay visible.

### Output, control and settings

- **MultiCorder**: each checked input gets its own `Recorder`; on every tick the main window takes that input's own picture with `renderInputFrame()` and calls `submit()`. File names include the input name, timestamp and index to avoid overwrites, and every write pipe is closed on stop.
- **SRT output**: `Recorder::startStreaming()` picks the container muxer from the URL: `srt://` / `udp://` / `rist://` → `mpegts`, `rtsp://` → `rtsp` over TCP, everything else → `flv`. It does not need libsrt's C++ API and reuses ffmpeg's protocol layer directly.
- **Web controller**: the local Qt lacks the WebSockets module Qt HttpServer needs, so a minimal HTTP/1.1 server is built on `QTcpServer`: it reads request headers, Content-Length and form bodies, always answers with `Content-Length` and closes the connection. State and commands arrive through `std::function` callbacks, so the transport does not depend on `MainWindow`.
- **Tally**: UDP uses `writeDatagram` directly; TCP connects non-blocking and queues writes while disconnected; serial uses `QSerialPort`. All three share a newline-delimited text protocol and deduplicate state so nothing is resent every tick.
- **Scripting**: `QJSEngine` only exposes whitelisted `Q_INVOKABLE` methods; `ScriptRunner` takes explicit `CppOwnership` so parentless objects are not collected by the JS engine. Script errors report a line number and never interrupt the show.
- **Activators and alerts**: `AppSettings::ActivatorRule` maps event names to `performCommand()`; `AlertOverlay` paints a banner with `QPainter` by alert layer (1 = top, 4 = bottom) and fades it out by remaining time without touching the project.
- **Applying settings**: `AppSettings` is the single persistence entry point; `MainWindow::applyAppSettings()` restarts web / tally / audio monitoring from the new values and adjusts the tick interval and thumbnail throttle. The settings dialog edits a copy and only writes and applies on OK.

### Tests

- `mixvera_new_services_tests` covers the AppSettings JSON round-trip and boundary clamping, the ReplayBuffer frame-rate limit / eviction / decoding, the web controller's auth / state / commands / form bodies, tally UDP messages and reconnect resend, script host calls and errors, alert layer painting, and the 16 settings pages plus the AppSettings control round-trip.
- The Input Select regression walks all 21 categories, asserting that every one is available, that the descriptor kinds match the list metadata, and that stream and browser URLs land in the parameters.

## 0.9.1 increment: DSP, Stinger, PTZ, telestrator, data sources and multi-target streaming

The rule has not changed: **the interface only shows data that really exists**, so every new control in this release has a real backend and anything that does not work is written down as explicitly out of scope.

### Audio: six buses and a processing chain

- **Why six buses**: `AudioChannelState::mixerMask` already existed with six bits and nothing consumed it. 0.9.1 defines bit 0 as PGM and bits 1–5 as AUX 1–5, adding no storage: an older project simply reads as "everything to PGM".
- **Why the chain sits on the input**: per-bus processing needs a full state and UI per bus, while what operators actually adjust is "this microphone is dull / too hot". Implemented once on the input, both AUX and PGM benefit.
- **Why 20 ms blocks**: it reuses the 0.9 tick. Parameters take effect per block and the fader ramps linearly across a block, so there is no zipper noise and the DSP does not have to move to an audio thread. Gate and compressor envelopes stay per sample, so attack and release times are real.
- **Why no look-ahead**: look-ahead introduces fixed delay, and the mix would no longer line up with the picture. The limiter is a zero-latency feedback design instead; in theory it can overshoot for one sample, and −0.5 dBFS of headroom covers that. The settings page says so rather than hiding it.
- **Why pre- and post-fader metering**: pre-fader shows how hot the source is, post-fader how hot the send is, and gain reduction is a third, separate question. They are three different things to watch while mixing.

### Transition: Stinger

- The cut point is **milliseconds into the clip**, not a percentage: an editor knows "frame 12 is fully black", not "38 %".
- Timing reuses `TransitionService`'s single `position`; `release()` decides completion from the slot's cut point, so it cannot fight the 0.5 threshold and no second timer is needed.
- The decoder is separate on purpose: both existing paths drop alpha (one reads into `RGB32`, the other fixes `bgra`), so reusing them would mean no transparent area at all. The new decoder asks ffmpeg for `rgba` and falls back to keying a black background, which covers RGB-only exports.
- Clip audio is muted by default: a live stinger usually comes with its own effect, and mixing it into the programme bus means muting it again.

### PTZ: VISCA over IP only

- UDP 52381 only: it is the one protocol widely available on both consumer and professional cameras without a vendor SDK. ONVIF needs SOAP plus WS-Discovery and serial VISCA needs RS-232 hardware; both are listed as out of scope.
- One command in flight at a time: a camera that is sent faster than it answers drops commands, so the queue paces itself on the reply rather than on a timer.
- Presets live in the project, not in the camera: the project follows the show, and presets stay meaningful when a camera of the same model is swapped in.

### Telestrator

- Strokes store **normalised programme coordinates**: switching the canvas from 1920×1080 to 1080×1920, resizing the window or swapping PGM / PVW leaves a stroke on the same part of the picture.
- Drawn above the overlays: it annotates the final picture rather than being part of the programme content.
- **Kept out of MultiCorder**: multi-path recording exists to give each input a clean frame, and annotations should not contaminate the material. The symmetric item is listed as out of scope.
- The mouse mapping rejects the letterbox bars: a monitor letterboxes by design, and a click on the bar must not leave a mark in the corner of the frame.

### Data sources

- The **existing `titleText:` key plus `{{name}}`** is used instead of introducing `DataFlags`: the binding mechanism already exists, and a second one would only leave two systems side by side.
- One tick checks every source instead of one timer per source: a scoreboard can have a dozen sources, and a dozen timers buy nothing.
- A failure keeps the last value and flags it stale: on air a frozen number beats a line of error text.
- The 250 ms floor exists because polling your own HTTP service four or more times a second is self-inflicted denial of service, not a feature.

### Encoding and multi-target streaming

- Probing and initialisation are separate: `ffmpeg -encoders` listing NVENC does not mean the driver on this machine can open it. The flow is probe → attempt → verify the first packet → downgrade, and the reason for a downgrade must be visible in the interface.
- One worker thread and one bounded queue per target: 0.8's silent `bytesToWrite()` skip produced per-target A/V drift once there was more than one target; back pressure plus a drop counter turns that into a visible metric.
- The protocol × codec matrix is enforced in the dialog: HEVC over plain RTMP is greyed out rather than failing after the user has gone live.

### Title Effect and region keying

- `QGraphicsEffect` does nothing on the `QPainter → QImage` path, hence the hand-written separable convolution. Premultiplied alpha has to be divided out before the passes and multiplied back afterwards, otherwise edges darken — the easiest thing to get wrong in this release, and there is a dedicated test case for it.
- The three performance guards (bounding box, downsampling, static cache) are the difference between "available" and "safe to use": a static title is computed once for a whole show.
- All three region-keying parameters start with `chroma`, so they automatically land in `providerParams()`'s strip list and dragging them never rebuilds a capture device — a rule set in 0.6 that every new parameter has to follow.

### Tests

- Ten new targets, one per area, so a failure names the area; `mixvera_new_services_tests` now asserts the 20 settings pages in their fixed order.

## Boundaries

- NDI inputs require NDI 5/6 Runtime to be installed; Mixvera does not bundle or download it and only shows a placeholder without it. DeckLink / AJA / Magewell still need vendor SDKs and hardware.
- Browser, video call and Zoom inputs are Edge app-window captures and the window must stay visible; minimising, closing or fully covering it can stop the updates.
- PowerPoint input requires desktop PowerPoint; the export is asynchronous, so a deck change waits for the first PNG pass.
- MultiCorder encodes each path separately, CPU / disk use grow linearly with the number of checked inputs, and recordings never carry annotations. Instant Replay is fixed at 10 fps, 30 seconds and 960×540, without multi-channel or a marker timeline.
- The web controller is plain HTTP without TLS; with LAN enabled you must set a token or listen on localhost only. Tally is a newline text protocol without MIDI / GPI hardware support.
- Mixing has no look-ahead limiting, true peak or EBU R128 loudness; there are no buses beyond A–F and no per-bus EQ or compression. Pre-fader AUX sends and a separately processed monitor mix are not implemented.
- No separate bitmap icons are provided for high DPI; Qt scales the SVG icons.
- The monitor stays near-black in the Daylight theme on purpose: the program picture should not shift because the interface got brighter.
- Overlays support full screen and picture-in-picture, geometry, opacity, pan / zoom / rotate, borders and auto-hide; Stinger is a transition rather than an overlay, and per-layer effect animation and drag editing are still not implemented. For complex layouts, put the content in a scene and use that as the overlay input.
- Input effects run per pixel on the UI thread; at 1080p30 with crop, colour and sharpen all on, CPU use rises noticeably. Neutral parameters return early, but 4K or several inputs with effects can still drop frames.
- Countdowns use the real clock (`countdownEnd` timestamp), and pause / resume converts the remaining milliseconds; a title package countdown field uses the format segment after `|`.
- Keying covers the whole frame, a rectangle or a polygon, but there is no AI keying; with difficult lighting the similarity / smoothness / spill parameters are adjusted by hand.
- Title packages are read-only: the common subset of the package document is supported (elements, brushes, Storyboard, Ticker, clock, QR) plus the `Effect` subtree (blur / shadow / glow / skew / flip), but not the full `Layer.Composition` / `Storyboard.Animations` engine or `DataFlags` binding, and `.pag` / `.vzae` effect titles, `.mov` alpha animations and online titles are not read either. Mixvera never writes back to `.gtzip`.
- PTZ is VISCA over IP (UDP 52381) only: no ONVIF, vendor SDK or serial VISCA.
- Annotations stay out of MultiCorder; a per-target "include annotations" switch is left for a later version.
- HEVC works over SRT / UDP / RTP, and over RTMP only with enhanced RTMP enabled (best effort).
- Package text is laid out with Qt font metrics; when a template's font is missing the system font chain is used and wrapping and kerning may differ slightly.
- Portrait only changes the canvas orientation; the workspace is still two landscape monitors and there is no interface layout mode.
- No third-party QSS text, icons, fonts, language-pack strings, window coordinates or title templates are copied.
