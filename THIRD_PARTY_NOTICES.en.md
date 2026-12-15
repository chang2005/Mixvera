# Third Party Notices

[简体中文](THIRD_PARTY_NOTICES.md) ｜ **English**

Mixvera's own source lives in this repository; the third-party components it depends on or invokes are listed below.

## nlohmann/json 3.11.3

- Licence: MIT
- Source: https://github.com/nlohmann/json
- Location: `third_party/nlohmann/json.hpp` (single header, compiled into the application)

## Qt 6

- Licence: LGPLv3 / GPLv2 / GPLv3 / commercial, depending on module and configuration
- Source: https://www.qt.io/
- Modules used: Core, Gui, Widgets, Multimedia, Network, SerialPort, Qml, Test
- The release package ships these as DLLs deployed by `windeployqt`; under LGPLv3 they can be replaced by your own build

## ffmpeg (optional, bundled only when packaging with `-Ffmpeg`)

- Licence: LGPLv2.1 or later for the default build; a GPL build such as the Gyan "full" build is GPLv3. The licence text of the bundled binary is copied into the package as `ffmpeg\bin\FFMPEG-LICENSE.txt`
- Source: https://ffmpeg.org/
- Role: external process for recording, streaming, DVD and stream inputs. Mixvera invokes it as a separate executable and does not link against it
- The repository never contains ffmpeg binaries; only the packaged release may

## NDI runtime (optional, not redistributed)

- Licence: NewTek / Vizrt NDI SDK licence
- Source: https://ndi.video/
- Role: NDI inputs load the NDI 5/6 runtime already installed on the system at run time through `QLibrary`
- Mixvera does not bundle, download or redistribute the NDI runtime, and carries no SDK headers

## System components

- Windows `user32` / `gdi32` / `dwmapi` and friends: desktop and window capture
- Microsoft Edge: browser / video call / Zoom inputs launch the locally installed Edge with `--app`
- Desktop Microsoft PowerPoint: the PowerPoint input exports slides through PowerShell COM
