# 第三方依赖与许可

**简体中文** ｜ [English](THIRD_PARTY_NOTICES.en.md)

Mixvera 自身的源代码见仓库根目录；下面列出它依赖或调用的第三方组件及其许可。

## nlohmann/json 3.11.3

- 许可：MIT
- 来源：https://github.com/nlohmann/json
- 位置：`third_party/nlohmann/json.hpp`（单头文件，随源码编译进程序）

## Qt 6

- 许可：LGPLv3 / GPLv2 / GPLv3 / 商业许可，取决于模块与配置
- 来源：https://www.qt.io/
- 使用模块：Core、Gui、Widgets、Multimedia、Network、SerialPort、Qml、Test
- 发布包由 `windeployqt` 部署动态库；按 LGPLv3 使用时可自行替换这些 DLL

## ffmpeg（可选，仅在打包时用 `-Ffmpeg` 附带）

- 许可：默认构建为 LGPLv2.1 或更高；GPL 构建（例如 Gyan 的 “full” 版本）为 GPLv3。随包附带的二进制许可文本会复制到包内的 `ffmpeg\bin\FFMPEG-LICENSE.txt`
- 来源：https://ffmpeg.org/
- 用途：录制、推流、DVD 与流输入的外部进程。Mixvera 以独立可执行文件调用它，不做链接
- 仓库永不包含 ffmpeg 二进制；只有打包出来的发布包可能附带

## NDI Runtime（可选，不随包分发）

- 许可：NewTek / Vizrt NDI SDK 许可
- 来源：https://ndi.video/
- 用途：NDI 输入通过 `QLibrary` 在运行时动态加载系统已安装的 NDI 5/6 Runtime
- Mixvera 不捆绑、不下载、不分发 NDI Runtime，也不包含 SDK 头文件

## 系统组件

- Windows 的 `user32` / `gdi32` / `dwmapi` 等系统库：用于桌面与窗口采集
- Microsoft Edge：浏览器 / 视频通话 / Zoom 输入以 `--app` 方式启动本机已安装的 Edge
- 桌面版 Microsoft PowerPoint：PowerPoint 输入通过 PowerShell COM 导出幻灯片
