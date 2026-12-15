# Third Party Notices

## nlohmann/json 3.11.3

- License: MIT
- Source: https://github.com/nlohmann/json
- File: `third_party/nlohmann/json.hpp`

## Qt 6

- License: LGPLv3 / GPLv2 / GPLv3 / commercial, depending on module and configuration
- Source: https://www.qt.io/


## ffmpeg (optional, bundled only when packaging with `-Ffmpeg`)

- License: LGPLv2.1 or later for the default build; a GPL build such as the
  Gyan "full" build is GPLv3. The licence text of the bundled binary is
  copied into the package as `ffmpeg\bin\FFMPEG-LICENSE.txt`
- Source: https://ffmpeg.org/
- Role: external process for recording, streaming, DVD and stream inputs.
  Mixvera invokes it as a separate executable and does not link against it
- The repository never contains ffmpeg binaries; only the packaged release may
