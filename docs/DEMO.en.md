# Mixvera usage guide

[简体中文](DEMO.md) ｜ **English**

This release is usable as a real switcher: take live sources, build scenes, switch, mix audio and record. It ships a dual-monitor director workspace and full Simplified Chinese support.

## 1. First launch

The start-up "Welcome" project already contains:

- `Camera 1`: an active test pattern with a scan band and timecode
- `Camera 2`: a solid colour slate
- `Mixvera Title`: a title layer
- `Scene 1`: test pattern + title
- `Scene 2`: solid colour + translucent title

PGM shows Scene 1 and PVW shows Scene 2; press `Space` for a cut or `Enter` for a 500 ms fade right away.

### Layout

- **Preview left, program right**: the preview header is orange, the program header green
- **Central transition column**: cut, auto, fade / wipe / slide / zoom, FTB, T-BAR
- **Bottom input strip**: thumbnails, numbering, names, PGM/PVW buttons, category filters and search
- **Bottom function bar**: `+ Add Input`, `Record`, `Stream`
- **Top bar**: `Scenes` / `Mixer` toggles, `Settings`, `Fullscreen`, REC/STREAM status

### Language

A Chinese system shows Simplified Chinese at start-up. You can also pick Chinese or English under `Settings → Display` (applies on the next start), or force it on the command line:

```powershell
.\Mixvera.exe --lang zh_CN
.\Mixvera.exe --lang en
```

## 2. Adding real inputs

Click **+ Add Input** at the bottom (or `Ctrl+I`) and pick a type:

| Type | What to choose |
| --- | --- |
| Screen capture | Display index (the dialog lists resolutions) |
| Window capture | Window title (the list can be refreshed) |
| Camera | Camera device |
| Image | Image file (png / jpg / bmp / webp / gif) |
| Media file | Video or audio file (loops) |
| Title | Text, size, alignment, colour |
| Colour | A colour |
| Test pattern | SMPTE colour bars |

A new input is added to the current scene automatically and appears in the bottom input strip.

> Screen capture grabs the whole desktop. With Mixvera in front you will see a picture-in-picture recursion, which is expected.

## 3. Organising scenes

Click **Scenes** in the top bar to open the left panel:

- `+` creates a scene, `⧉` duplicates it, `−` removes it
- A single click sets preview (PVW), a double click cuts it to program (PGM)
- The context menu renames, duplicates and removes

**Sources** are the layers of the current scene, bottom to top:

- The checkbox toggles a layer
- The context menu moves a layer up or down, or removes it from the scene
- `+` adds one of the existing inputs to the current scene

## 4. Switching and transitions

- **Cut** (`Space`): switch immediately
- **Auto** (`Enter`): run the current transition with its duration
- **Fade / wipe / slide / zoom**: four transition types
- **T-BAR**: a manual fader; release past 50 % to complete, below 50 % to roll back
- **FTB**: fade to black

The PGM monitor shows the mixed frame and a `MIX xx%` readout during a transition.

## 5. Audio

Click **Mixer** in the top bar to open the mixer on the right:

- Inputs with audio (camera / video / video playlist / video delay / audio file) get a channel strip about 74 px wide
- The fader sets gain (−60…+12 dB, double-click to reset to 0 dB), `M` mutes and `S` solos (keeps only soloed channels)
- Each strip has a live peak meter; the MASTER strip on the right has a master fader, `M` and a master meter scaled at 0 / −6 / −12 / −24 / −48 dB
- Every audible channel is summed at 48 kHz stereo: that is the **programme mix bus**, and it goes both to the monitoring output and — with the video — into recordings and streams

Under **Settings → Audio Output** you can:

- choose the monitoring output device and toggle "monitor on this output" (use headphones to avoid feedback)
- set master gain, master mute and "include the mix in recordings and streams"

Where the audio comes from: media files, video playlists and video delay hand their decoded PCM back through `QAudioBufferOutput`, while cameras and audio inputs capture a device through `QAudioSource`. Both feed the same bus, so the faders apply to them equally.

## 6. Recording and streaming

- **Record**: start recording, the `REC` pill in the top bar starts counting, click again to stop
- **Stream**: pushes to the RTMP address from settings, and the `STREAM` pill counts

Both run through ffmpeg's raw frame pipe and need `ffmpeg` on `PATH`. The recording directory and stream address live in **Settings**:

- An empty recording directory means `%USERPROFILE%/Videos/Mixvera`
- A stream URL looks like `rtmp://live.example.com/app`; the stream key is a separate field and is appended at start-up

Recording files are named `Mixvera_yyyyMMdd_HHmmss.mp4` and carry an AAC stereo audio track.

![Screen capture example](demo/mixvera-screen.png)

## 7. Projects and shortcuts

The project is saved automatically to `%APPDATA%/Mixvera/project.json`, written again on exit and restored at start-up. Use `File → Save Project As…` and `File → Open Project…`, or the command line:

```powershell
.\Mixvera.exe --project D:\shows\demo.json
```

| Key | Action |
| --- | --- |
| `Space` | Cut |
| `Enter` | Auto transition |
| `F11` / `Esc` | Fullscreen / leave fullscreen |
| `Ctrl+R` | Start / stop recording |
| `Ctrl+I` | Add input |
| `Ctrl+S` / `Ctrl+O` | Save / open project |

## 8. Troubleshooting

**Black screen after start-up, or no picture in a recording**
Check whether the monitor says "no signal". Cameras and video files need the Qt Multimedia backend; if the log says `No QtMultimedia backends found`, the `multimedia/` plugin directory is missing beside the exe. Regenerate the portable package with the repository script:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\package.ps1
```

**A missing DLL on another computer**
First check that the whole `Mixvera-<version>-windows-x64` folder was copied, not just `Mixvera.exe` — the `platforms\`, `imageformats\` and `multimedia\` plugin directories have to sit beside the exe. Since 0.9.0 the exe links the MinGW runtime statically and no longer needs `libgcc_s_seh-1.dll` or `libstdc++-6.dll`; `scripts/package.ps1` also writes a `qt.conf` and points `QT_PLUGIN_PATH` back at the application directory at start-up, so another Qt application cannot redirect it. A dialog about a missing `platforms\qwindows.dll` means the files were copied apart.

**Recording says ffmpeg was not found**
Put `ffmpeg.exe` beside the exe, under `ffmpeg\bin\` or `bin\`, set `MIXVERA_FFMPEG`, or add it to `PATH` — those are checked in that order. `-Ffmpeg <ffmpeg bin directory>` bundles it into the package. The repository does not ship ffmpeg.

**Chinese does not appear**
Make sure `translations/mixvera_zh_CN.qm` is compiled and shipped next to the exe; `--lang zh_CN` bypasses `QSettings`. If it still shows English, check that the `.ts` contexts carry the `mixvera::ui::` prefix.

**Screenshot mode**

```powershell
.\Mixvera.exe --no-restore --lang zh_CN --screenshot out.png --screenshot-delay 2000
.\Mixvera.exe --no-restore --dump-ui ui-tree.txt
```

`--dump-ui` writes the widget tree (class, object name, geometry, text), useful for checking layout without a display.
