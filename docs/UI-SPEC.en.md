# Mixvera interface specification

[简体中文](UI-SPEC.md) ｜ **English**

This document records Mixvera's interface layout, colours and terminology, covering the `0.3.0` layout, the `0.4.0` themes / mixer / settings dialog, the overlays / transitions / titles / portrait canvas / keying / captions / title packages of `0.5.0`–`0.6.0`, the workspace, Input Select, settings categories and control interfaces of `0.7.0`–`0.8.0`, the mix-bus metering and master output controls of `0.9.0`, and the 0.9.1 six-bus mixer, Stinger transition, the PTZ / Data Sources / Stream Targets settings pages and the telestrator toolbar. Implementation conventions (token table, sizes, interaction) live in [DESIGN.en.md](DESIGN.en.md).

## Main window layout and colours

The main workspace structure has been stable since 0.3:

- A menu and toolbar at the top; the `REC` / `STREAM` status area at the right end
- The workspace, left to right: **preview monitor** (orange title bar) → **vertical transition column** → **program monitor** (green title bar)
- The transition column, top to bottom: quick play, `Cut`, `Auto`, transition type, `FTB`, transition slots 1–4, horizontal `T-Bar`, MIX readout and duration
- The **horizontal input strip** at the bottom: each input has a thumbnail and a title bar, PGM green and PVW orange; a category filter and search box sit above it
- Below the strip, the action bar: `Add Input`, `Record`, `External`, `Stream`, `MultiCorder`, `PlayList`, `Overlay`, `Snapshot`
- A status bar at the very bottom

The main Charcoal colours:

| Region | Colour |
| --- | --- |
| Main window background | `#1E2328` |
| Transition panel | `#404B56` |
| Input strip / footer | `#293038` |
| Status bar | `#0A0F14` |
| Preview title bar | `#FF8C00` |
| Program / PGM title bar | `#006400` |
| Category tags (purple / navy) | `#800080` / `#191970` |

Adopted: preview left, program right, a 164 px vertical transition column between them; a horizontal input strip with a footer below; scene / source and mixer as collapsible side panels; the top bar keeping brand, project name, panel toggles, settings, full screen and REC/STREAM. These values are written in `theme.cpp` and `stage_view.cpp`; preview orange and program green are the usual production signal colours.

## 0.4: themes, mixer and settings

### Themes

| Theme | Design | How it is adopted |
| --- | --- | --- |
| Charcoal | Charcoal three-level surfaces with an orange control accent | The default theme's window, transition panel and signal colours |
| Yami | Blue-grey three-level surfaces (`#13141A` / `#1D1F26` / `#272A33`) with a blue accent `#284CB8` | A direct token mapping: `window` / `surface` / `raised` / `accent` |
| Daylight | Light background `#EEF1F5`, dark text `#1B2430`, dark orange accent `#C2410C` | A light high-contrast theme built on the same information hierarchy |

The three themes share one QSS template and one set of 47 tokens; preview orange, program green and record red stay as **functional signal colours** in every theme (Daylight uses slightly darker variants of the same hues to keep contrast on white).

### Mixer

- Vertical strips, horizontally scrollable; each strip runs number, name, dB value, peak meter, fader, `M`/`S`
- The master has its own strip: master fader, `M`, and a master meter marked 0 / -6 / -12 / -24 / -48 dB
- Master meter segment semantics: normal green, warning yellow, clipping red (`#37D247` / `#E5AF24` / `#C01C37`)
- From 0.9 every channel strip carries a 48 px live peak meter; the master and channel meters share the 150 ms peak hold and 6 dB per-tick fall

### Settings

The settings dialog uses category navigation on the left and pages on the right; theme cards preview live, and cancelling restores the previous theme. The six 0.4 pages (General / Video / Audio / Output / Shortcuts / About) grew to 16 in 0.7.

## Chinese terminology

Mixvera's Chinese terminology follows the wording common in live production:

| English | This project |
| --- | --- |
| Cut | 硬切 |
| Fade | 淡入淡出 |
| Wipe | 划像 |
| Slide | 滑动 |
| Zoom | 缩放 |
| Record | 录制 |
| Stream | 推流 |
| Preview | 预览 |
| Program | 节目 |
| Audio Mixer | 调音台 |

"硬切" emphasises that Cut has no transition; "调音台" is the more usual live-production name than a literal "audio mixer". The English interface keeps the `CUT` / `AUTO` / `FTB` / `T-BAR` abbreviations.

## 0.5: overlays and titles

| Interface element | Where |
| --- | --- |
| Footer overlay row (OVERLAY 1–4, click toggles / right-click picks an input) | `main_window.cpp` footer, `OverlayLayer` |
| Preview overlay check box | Footer `PVW OVL` (`previewOverlaysToggle`) |
| Input strip right-click "Overlay" submenu | `input_panel.cpp` `showContextMenu` |
| Fly / Cube transition buttons (2×3 grid) | `transition_bar.cpp`, `compositor.cpp` `mix()` |
| Four title styles: full screen / lower third / countdown / scoreboard | `source_providers.cpp` `TitleProvider`, `add_input_dialog.cpp` |
| Title control submenu (countdown start/pause/reset, score ±1) | `input_panel.cpp`, `main_window.cpp` `onTitleAction` |
| Snapshot button and `Ctrl+Shift+P` | `main_window.cpp` `onSnapshot` |

## 0.6: portrait, keying and captions

| Interface element | Where |
| --- | --- |
| Portrait / landscape canvas | Canvas presets (1080×1920 / 720×1280 / 1080×1080), View → Landscape / Portrait mode, `--canvas` |
| Blue / green keying | Input properties "CHROMA KEY": green screen / blue screen / custom colour |
| Keying parameter groups | `chromaColor` / `chromaSimilarity` / `chromaSmoothness` / `chromaSpill`; key colour + tolerance + edge + spill |
| Caption bar / ticker | Multi-line preset text plus per-line switching in the input strip context menu; scroll speed 20–800 px/s |

Keying stays a full-frame key without region limits or shaped masks; captions use no online service.

## 0.6 (continued): title packages and display modes

### Title packages

Add Input → Title → the "Title package" row (path + `Browse…` + `Elements…`); the package info label shows the number of editable elements, and under the package style the "Caption text" multi-line box holds the per-line text. The input strip context menu offers "Save title preset…", "Previous / Next title preset", "Delete title preset", "Set title text…", "Previous / Next caption line" and "Clear title text".

Package documents support `.gtzip` (`document.xml` + `resources.xml` in a zip), loose `.xaml` and uncompressed directories; elements, brushes, Storyboard, Ticker, clock and QR semantics render from the document. The repository ships no third-party templates.

### Display mode

| Interface element | Where |
| --- | --- |
| Settings → Video "Display mode" combo | `settings_dialog.cpp` `canvasMode` |
| Mutually exclusive landscape / portrait in the View menu | `main_window.cpp` `landscapeAction` / `portraitAction` |
| `--mode landscape\|portrait` | `apps/mixvera/main.cpp` |

## Deliberately not done

- No third-party icons, QSS text, bitmap assets or language-pack strings are copied
- No capabilities that depend on vendor SDKs or online services: DeckLink capture cards, PTZ, Telestrator, Stinger video, online titles and AI speech captions
- No virtual camera, scene collections or other out-of-scope features
- Title packages render read-only; the demo package in the repository is drawn here

## 0.7: workspace and Input Select

| Interface | Where | Notes |
| --- | --- | --- |
| 44 px top bar | `main_window.cpp` | Preset shortcuts, project name, scene / mixer toggles, settings / full screen, REC / STREAM |
| 164 px transition column | `TransitionBar` | Quick Play, Cut, Auto, Fade / Merge / Wipe / CubeZoom, Zoom / Fly, FTB, slots 1–4, horizontal T-Bar, MIX and duration |
| 208×190 input card | `InputTile` | Two button rows; overlay buttons light up from the project, loop / mute write back to parameters |
| 58 px footer | `main_window.cpp` | Add input / record / external / stream / multicorder / playlist / overlay / snapshot, overlays 1–4 and preview overlay on the right |
| Input Select 184 px list | `AddInputDialog` | All 21 entries creatable from 0.8 |
| Video page recent files, alpha, interlaced, count, clear | Input Select video page | Last 12, alpha / interlaced parameters, batches of 1–99, clear |
| Detail tabs Chroma Key / Input Effects | Input Select | Unsupported inputs disable the keying tab and switch to input effects |
| 16 settings categories | `SettingsDialog` navigation | Display / Output / I / SRT / Options / Performance / Decoders / Recording / External / Audio / Audio output / Web controller / Tally / Shortcuts / Activators / Scripting / Alerts / About |
| Add Input Photos / Image Sequence / Video Playlist / Video Delay | Input type list | Parameters trimmed to the common ones |
| INPUT EFFECTS panel | Input Select | Position, crop, border, colour; scene item layout stays separate |
| Footer PlayList / Output menu / `PlaylistDialog` | Playlist | Per-item duration and transition, loop / manual / clear overlays |
| Settings → Output / `RecordingInfoDialog` | Recording | Container, bitrate, fragmented MP4; status and file information |
| External Output / Settings → Output | Second screen | Frameless full screen, always on top, hidden cursor |
| View → MultiView | Multiview | One window, fixed layout |
| `OverlaySettingsDialog` | Overlay settings | Four layers: full screen / PIP, geometry, opacity, transform, border, auto-hide |
| File menu / settings storage | Presets | Last 10, last preset, preset folder, dirty flag, close confirmation, missing media relinking |
| Settings → Shortcuts | Shortcuts | Table editing, find by key, restore defaults, conflict detection |

### Workspace and Input Select

- **Workspace**: from top to bottom the window is a 44 px top bar, the 164 px transition column, a 246 px input strip and a 58 px footer. Input cards are fixed at 208×190 with an orange preview outline and a green program outline; the buttons take two rows, overlays 1–4 light up from the project state, and loop and mute write straight back to the input parameters.
- **Transition column**: quick play, cut, auto, Fade / Merge / Wipe / CubeZoom, Zoom / Fly, FTB, transition slots 1–4, the horizontal T-Bar and the duration all stack in one column; AUTO swaps PGM / PVW on completion and returns the progress to 0.
- **Input Select**: the 184 px category list on the left runs Video, Camera, Screen, Window, Image, Photos, Image Sequence, Video Playlist, Video Delay, Title, Colour, Test Pattern, then DVD, NDI, Stream / SRT, Instant Replay, PowerPoint, Virtual Set, Web Browser, Video Call, Zoom. All 21 are creatable from 0.8, and the detail page follows the input kind; inputs that support keying enable the Chroma Key page and the rest switch to Input Effects automatically. The video page supports the last 12 recent files, alpha, interlaced, count (1–99) and clear, and batch adds produce a unique id and a non-duplicate name per copy.
- **Settings**: 16 categories in the left navigation, each page with import / export, restore defaults and advanced settings in the footer.
- **AUTO flashback**: the transition tick advances AUTO and completes `take()` at 100 % before sampling and rendering PGM / PVW; otherwise the finishing frame still renders the old program and the switch lands a frame later, producing a one-frame flashback. The regression test samples the program picture roughly every 2 ms after AUTO and asserts that no old frame appears after the first new one.

## 0.8: the completed input pages, settings pages and control interfaces

| Interface | Contents |
| --- | --- |
| Input Select → DVD | Disc image / VIDEO_TS path, loop; note that the DVD menu is skipped |
| Input Select → NDI | Editable source combo, refresh; placeholder note when the runtime is missing |
| Input Select → Stream / SRT | URL, decode frame rate, reconnect; URL is required |
| Input Select → Instant Replay | Replay window 1–30 s, speed 10–400 %, loop; double-click / Reset for a new clip |
| Input Select → PowerPoint | Presentation path, slide interval, loop; COM export note |
| Input Select → Virtual Set | Camera, background image, presenter scale; key colour comes from the Chroma Key page |
| Input Select → Web Browser / Video Call / Zoom | Address, window width and height; the placeholder note follows the category (plain URL / meeting link / Zoom web join link) |
| Settings → Options | Input default alpha / interlaced, add to scene, send to preview; PlayList and MultiCorder notes |
| Settings → Performance | Preview refresh (follow project fps or 1–60 fps), thumbnail frame rate (1–30 fps); program output is not limited |
| Settings → Decoders | Hardware acceleration combo plus ffmpeg / NDI runtime status; names the affected inputs when ffmpeg is missing |
| Settings → Audio output | Meter input device, monitoring output device, monitoring switch and level; default-device options; the PROGRAMME BUS card (master gain slider, master mute, include in recordings and streams) |
| Settings → Web controller | Switch, port, LAN, token generation; shows the remote URL and the API list |
| Settings → Tally | Switch, UDP / TCP / serial, host / port / baud rate, send test; newline text protocol |
| Settings → Activators | Rule table: enabled, event, trigger input, action, target input, layer; add / remove |
| Settings → Scripting | Monospace JavaScript editor, run script, reset example and API summary |
| Settings → Alerts | Text, duration, overlay layer, colour, show test alert |
| Footer → MultiCorder | Input checklist, select all / none, output folder, start / stop and status |

- The settings dialog always shows the current version at the bottom; the footer import / export / defaults apply to every page, and the main window applies the changes as soon as `OK` is pressed.
- The web remote page matches the desktop theme: PROGRAM / PREVIEW / REC / STREAM on top, CUT / AUTO / SNAPSHOT / REC / STREAM in the middle, input buttons that switch program on left-click and preview on right-click, and an alert box at the bottom.
- New screenshots: `docs/demo/mixvera-0.8-workspace-zh.png`, `mixvera-0.8-input-stream-zh.png`, `mixvera-0.8-input-browser-zh.png`, `mixvera-0.8-settings-web-zh.png`, `mixvera-0.8-settings-tally-zh.png`, `mixvera-0.8-settings-activators-zh.png`, `mixvera-0.8-settings-scripting-zh.png`.

## 0.9: the mix bus

| Interface | Contents |
| --- | --- |
| Mixer channel strip | A 48 px peak meter under the name with the same ballistics as the master; double-click the fader to return to 0 dB |
| Mixer MASTER strip | Master fader (-60…+12 dB), `M` mute, a marked master meter and a dB readout |
| Settings → Audio output → PROGRAMME BUS | Master gain slider with a live dB readout, master mute, and the `Include the mix in recordings and streams` switch |
| Mixer footer hint | "Programme mix: every audible input is summed and recorded with the video." |

New screenshots: `docs/demo/mixvera-0.9-mixer-zh.png`, `mixvera-0.9-settings-audio-zh.png`.

## 0.9.1: six buses, Stinger and four new dialogs

| Interface | Contents |
| --- | --- |
| Transition column → Stinger | The `Stinger` type button; selecting it reveals "Choose Clip…", `Cut at` (milliseconds, 0 means the clip midpoint) and `Audio` (Mute / Play clip audio). With no clip chosen the button reads "No clip selected" |
| Mixer strip → DSP | A `DSP` button under the name, lit while the chain is enabled; opens that channel's DSP editor |
| Mixer strip → routing | Six small buttons, `PGM` and `1`–`5`, one per `mixerMask` bit; the pressed bits decide which buses the input feeds |
| Mixer AUX send rack | Five columns, `AUX 1`–`AUX 5`, right of the master strip, each with a send level, `M` mute and a peak meter; the hint reads "PGM is the master bus. AUX 1–5 carry the inputs routed to them, post-fader and before the master fader." |
| Settings → PTZ | A "PTZ" card (explanation when no camera is configured plus an "Open PTZ Controls…" button) and a "Presets" card |
| Settings → Data Sources | A "Named values" card (explanation when the list is empty plus an "Edit Data Sources…" button) and the binding / staleness notes |
| Settings → Audio DSP | Four cards: "Input chain", "Gate and compressor", "Buses" and "Recording source" |
| Settings → Stream Targets | A "Destinations" card (explanation when the list is empty plus an "Edit Stream Targets…" button) and the "Protocol × codec" notes |
| Tools menu | `PTZ Controls…` (`Ctrl+Alt+P`), `Telestrator` (checkable, `Ctrl+Alt+T`) and `Clear Annotations` |
| PTZ dialog | 8-way pad, zoom / focus rocker, six presets and a status line |
| Data Sources dialog | Name, kind (literal / file / HTTP), source, interval and enabled; the status line shows the last error or "stale" |
| Stream Targets dialog | A target table (enabled, name, URL, size, frame rate, bitrate, codec, bus) with a per-target editor |
| Title element dialog → Effect | Kind (Shadow / Glow / Blur / Skew / Flip X / Flip Y), amount, colour, offset and angle |
| Add Input → Chroma Key → Region | A scope selector (whole frame / rectangle / polygon), rectangle X / Y / W / H percentages and the polygon point list |

New screenshots, one per language:

- `mixvera-0.9-mixer-zh.png` / `-en.png` (workspace and mixer, including the Stinger button, the DSP buttons and the AUX rack)
- `mixvera-0.9.1-settings-dsp-zh.png` / `-en.png` (the Audio DSP page)
- `mixvera-0.9.1-settings-ptz-zh.png` / `-en.png` (the PTZ page)
- `mixvera-0.9.1-settings-data-zh.png` / `-en.png` (the Data Sources page)
- `mixvera-0.9.1-settings-stream-zh.png` / `-en.png` (the Stream Targets page)
- `mixvera-0.9.1-daylight-zh.png` / `-en.png` (the 0.9.1 workspace in the Daylight theme)
- `mixvera-demo-zh.png` / `-en.png` (the default project, whole window)

## Reproducing screenshots

Every interface state can be reproduced from the command line:

```powershell
.\build\mingw\Mixvera.exe --no-restore --lang zh_CN --theme charcoal --show-mixer --screenshot docs\demo\shot.png --screenshot-delay 2800
.\build\mingw\Mixvera.exe --no-restore --lang zh_CN --settings-screenshot docs\demo\settings.png --settings-page 1
.\build\mingw\Mixvera.exe --no-restore --lang zh_CN --add-input-screenshot docs\demo\add-input.png --add-input-category 0
```
