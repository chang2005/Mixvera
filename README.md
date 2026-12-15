# Mixvera

Mixvera 是一个面向现场导播场景的开源切换台。`0.9.0` 提供双监视器导播工作区、21 类输入来源、场景合成、九种转场、四路下游叠加层、蓝绿幕抠像、七种标题样式（含 GT 标题包装渲染）、**48 kHz 立体声混音总线**、MultiCorder 多路录制、带音频的 SRT / RTMP / RTSP / UDP 推流，以及 Web 控制器、Tally 灯、脚本、触发器与警报等控制能力。界面与全部文案支持简体中文。

**English documentation:** [README.en.md](README.en.md) · [CHANGELOG.en.md](CHANGELOG.en.md) · [docs/ARCHITECTURE.en.md](docs/ARCHITECTURE.en.md) · [docs/DESIGN.en.md](docs/DESIGN.en.md) · [docs/UI-SPEC.en.md](docs/UI-SPEC.en.md) · [docs/DEMO.en.md](docs/DEMO.en.md)

![Mixvera 0.9 中文工作区：节目 / 预览、转场列与带实时电平的调音台](docs/demo/mixvera-0.9-mixer-zh.png)

![Mixvera 0.9 设置 → 音频输出：主增益、静音与录制音频开关](docs/demo/mixvera-0.9-settings-audio-zh.png)

![Mixvera 0.8 Input Select：流 / SRT 输入与抠像页](docs/demo/mixvera-0.8-input-stream-zh.png)

![Mixvera 0.8 Input Select：网页浏览器 / 视频通话 / Zoom](docs/demo/mixvera-0.8-input-browser-zh.png)

![Mixvera 0.8 设置 → 网络控制器：端口、LAN 与 Token](docs/demo/mixvera-0.8-settings-web-zh.png)

## 功能总览

### 输入来源（21 类全部可用）

| 类别 | 实现 |
| --- | --- |
| 视频 / 图片 / 照片 / 图片序列 / 视频列表 / 视频延迟 | ffmpeg 与 Qt Multimedia 播放，循环、随机、幻灯片间隔、延迟队列 |
| 摄像头 | Qt Multimedia 采集 |
| 屏幕 / 窗口采集 | Win32 桌面与窗口抓取 |
| DVD | ffmpeg `dvdvideo` 读取 ISO / VIDEO_TS |
| NDI | 动态加载 NDI 5/6 Runtime，源发现 / 接收，BGRA / BGRX / UYVY |
| 流 / SRT | RTSP / SRT / RTMP / UDP / HTTP 拉流，解码帧率、断线重连、硬件加速 |
| 即时回放 | 进程级 JPEG 环形缓冲，10 fps、最长 30 秒、960×540 |
| PowerPoint | PowerShell COM 导出幻灯片 PNG，按间隔轮播 |
| 虚拟演播室 | 摄像头 + 内部抠像 + 背景图 + 主持人缩放 |
| 网页浏览器 / 视频通话 / Zoom | Edge `--app` 窗口 + Win32 `PrintWindow` 客户区捕获 |
| 标题 | 七种样式：全屏 / 下三分之一 / 倒计时 / 比分牌 / 字幕条 / 滚动字幕 / 标题包装 |
| 纯色 / 测试图案 | 垫场与信号检查 |

- **抠像**：任意采集、图片或视频输入可开启蓝 / 绿幕色度键控（相似度 / 平滑度 / 溢色抑制），也可选任意自定义色
- **输入效果**：平移、缩放、旋转、镜像、裁剪、圆角边框、亮度 / 对比度 / 饱和度 / 色相 / 伽马 / 锐化
- **标题包装**：读取 GT `.gtzip` / `.xaml` 包装文档，保留模板布局、动画、时钟、倒计时、比分、滚动字幕与二维码；支持元素覆盖与 10 组命名预置

### 导播

- 预览左 / 节目右双监视器，中央转场列：快速播放、硬切、自动、淡入淡出 / 混合 / 划像 / 立方缩放 / 缩放 / 飞入、FTB、四个转场槽、横向 T-Bar
- 四路下游叠加层（转场后、FTB 前），支持全屏 / 画中画、几何、透明度、变换、边框与自动隐藏
- 横向输入条：实时缩略图、编号、关闭 / 快速播放 / 硬切 / 循环、叠加层 1–4 / 音频 / 属性
- 播放列表（每项独立时长与转场）、MultiView、第二屏节目输出、快照
- 横屏 / 竖屏画布一键切换（1920×1080 / 1080×1920 / 1080×1080 / 720×1280 等预设）
- 17 个动作可自定义快捷键，含按键查找、冲突检测与恢复默认

### 音频

- **48 kHz 立体声混音总线**：每个输入的 PCM 先按源采样率线性插值重采样到 48 kHz 立体声，再按增益 / 静音 / 独奏求和，最后写入主输出；总线始终连续输出（含静音），因此音轨与视频轨时长一致
- 调音台通道条：编号、名称、增益 dB、竖向推子（-60…+12 dB）、静音 / 独奏、**实时峰值表**（150 ms 保持 + 6 dB/次回落）
- 主输出推子与静音按钮、带刻度的主电平表（0 / -6 / -12 / -24 / -48 dB）
- 音频来源：媒体文件、视频列表、视频延迟通过 `QAudioBufferOutput` 接入；摄像头与音频输入通过 `QAudioSource` 采集设备接入
- **录制 / 推流带音频**：混音总线通过回环 TCP 端口送入 ffmpeg（stdin 已被 rawvideo 占用），AAC 192 kbps 默认；每次录制或推流各开一条独立音频通道，停止时先关闭音频再结束 ffmpeg，容器才能正常收尾
- 音频监听：把混音总线送到所选输出设备，可用耳机避免啸叫

### 输出与控制

- **录制**：ffmpeg H.264 + AAC MP4 / MKV，视频码率、音频码率与容错 MP4 可配；`RecordingInfoDialog` 实时显示状态与文件信息
- **推流**：RTMP / RTSP / SRT / UDP / RIST，按 URL 自动选择封装
- **MultiCorder**：每个输入独立录制一份干净 H.264 文件
- **Web 控制器**：内置 HTTP 服务与触屏遥控页；`/api/status`、`/api/cut`、`/api/auto`、`/api/input/<name>`、`/api/transition/<name>`、`/api/snapshot`、`/api/alert`；支持 Token 与 LAN 开关
- **Tally 灯**：UDP / TCP / 串口输出 `PROGRAM` / `PREVIEW` / `CLEAR`，重连后自动重发
- **脚本**：JavaScript 宿主暴露 `mixvera.cut / auto / preview / setTitle / overlay / snapshot / record / stream / alert / log / status`
- **触发器**：按 `program.changed`、`preview.changed`、录制 / 推流开始结束、`input.added`、`replay.started` 执行切换、叠加、快照、录制、推流等动作
- **警报叠加**：按警报层（1 = 顶部，4 = 底部）绘制淡出横幅，可由设置、脚本、触发器或 Web 遥控触发

### 主题

- **Charcoal**（默认）：炭灰表面 + 橙色控制强调
- **Yami**：蓝灰表面 + 蓝色强调
- **Daylight**：浅色高对比，适合明亮导播间
- 47 个颜色 / 图标 token 驱动一份 QSS 模板与全部自绘控件；设置里选中主题即时预览

## 环境要求

- Windows 10/11 x64
- Qt 6.8.3 MinGW（Core / Gui / Widgets / Multimedia / Network / SerialPort / Qml）
- MinGW 13.1、CMake ≥ 3.28、Ninja
- ffmpeg（录制、推流与流 / DVD 输入需要）。查找顺序：环境变量 `MIXVERA_FFMPEG` → 程序目录下的 `ffmpeg.exe` / `ffmpeg\bin\ffmpeg.exe` / `bin\ffmpeg.exe` → `PATH`
- 可选：NDI 6 Runtime（NDI 输入）、桌面版 PowerPoint（PowerPoint 输入）、Microsoft Edge（浏览器输入）

## 从源码构建

```powershell
cmake --preset windows-mingw
cmake --build --preset windows-mingw
ctest --test-dir build/mingw --output-on-failure
```

`windows-mingw` 预设里的 Qt、MinGW、Ninja 路径在 `CMakePresets.json`，可按本机安装位置修改。

直接运行（Qt 已在 PATH 时）：

```powershell
.\build\mingw\Mixvera.exe
```

中文系统会自动显示中文；也可以显式指定语言与主题：

```powershell
.\build\mingw\Mixvera.exe --lang zh_CN
.\build\mingw\Mixvera.exe --lang en --theme yami
.\build\mingw\Mixvera.exe --theme daylight --show-mixer
```

### 常用命令行参数

| 参数 | 作用 |
| --- | --- |
| `--project <file>` | 启动时载入工程 |
| `--canvas WxH` | 覆盖画布尺寸（如 `1080x1920`） |
| `--mode landscape\|portrait` | 启动时切换画布方向 |
| `--lang zh_CN\|en` | 指定语言（等价 `MIXVERA_LANG`） |
| `--theme charcoal\|yami\|daylight` | 指定主题（等价 `MIXVERA_THEME`） |
| `--show-mixer` | 启动即展开调音台 |
| `--no-restore` | 忽略上次会话，使用默认工程 |
| `--screenshot <path>` | 延时后保存主窗口截图并退出 |
| `--settings-screenshot <path> --settings-page N` | 打开设置对话框指定页并截图 |
| `--add-input-screenshot <path> --add-input-category N` | 打开添加输入对话框指定类别并截图 |
| `--dump-ui <path>` | 输出控件树（类名、对象名、几何、文本） |

### 打包成独立运行

```powershell
powershell -ExecutionPolicy Bypass -File scripts\package.ps1
```

脚本会构建、暂存到 `build/dist/Mixvera-<version>-windows-x64`、调用 `windeployqt --compiler-runtime`、校验依赖是否齐全、打出 zip，最后用「PATH 里只有系统目录、Qt 插件变量全部清空」的环境启动一次截图冒烟测试——只有这一步通过，zip 才会写出来。

便携包为了在没装 Qt / MinGW 的电脑上直接运行做了四件事：

| 措施 | 解决的问题 |
| --- | --- |
| `Mixvera.exe` 用 `-static-libgcc -static-libstdc++` 链接 | 导入表里不再有 `libgcc_s_seh-1.dll`、`libstdc++-6.dll` |
| 随包写 `qt.conf`（`Prefix = .` / `Plugins = .`） | 目标机器上别的 Qt 程序把 `QT_PLUGIN_PATH` 指歪 |
| 启动时把 `QT_PLUGIN_PATH` 指回程序目录 | 同上，双保险 |
| 找不到 `platforms\qwindows.dll` 时弹窗说明 | 原来 Qt 静默中止，用户只看到一闪而过 |

`-Ffmpeg <ffmpeg bin 目录>` 可以把 `ffmpeg.exe` / `ffprobe.exe` 放进包的 `ffmpeg\bin\`，这样目标机器完全不需要装 ffmpeg。

### 更新翻译

```powershell
# 1. 提取新字符串（会保留已有译文）
D:\Qt\6.8.3\mingw_64\bin\lupdate.exe apps src -ts translations\mixvera_zh_CN.ts

# 2. 检查 translations\mixvera_zh_CN.ts：所有 context 必须是
#    mixvera::ui::类名（Qt 运行时按命名空间查找译文）
# 3. 编译并重新构建
D:\Qt\6.8.3\mingw_64\bin\lrelease.exe translations\mixvera_zh_CN.ts -qm translations\mixvera_zh_CN.qm
cmake --build build\mingw
```

## 工程文件

工程是纯 JSON（`core/project.cpp` 定义 schema）：画布尺寸与帧率（可为竖屏 / 方形）、全部输入及其采集参数（含抠像与输入效果）、标题样式与包装路径、包装元素覆盖（`titleText:` / `titleColor:` / `titleImage:`）、命名标题预置、场景图层几何、PGM/PVW、转场设置、四路叠加层、播放列表、输出配置。`文件 → 打开工程…` 可打开任意工程，`--project` 参数可在启动时载入。

## 测试

五个测试目标，全部通过：

| 目标 | 覆盖 |
| --- | --- |
| `mixvera_core_tests` | 切换与 T-Bar 释放逻辑 |
| `mixvera_project_tests` | 工程 JSON 往返、默认工程合法性、图层几何、Fly/Cube 转场键、叠加层往返与失效输入清理 |
| `mixvera_ui_smoke_tests` | 真实界面：默认工程、CUT/AUTO/T-Bar、监视器出帧、场景选择不递归、叠加层按钮开关、快照落盘、竖屏画布切换、字幕逐句切换、抠像参数往返、标题预置保存/切换/删除、Input Select 21 类全覆盖、界面录制落盘、三套主题样式表完整且应用到主窗口 |
| `mixvera_new_services_tests` | AppSettings JSON 往返与夹紧、ReplayBuffer、Web 控制器 HTTP / 鉴权 / 表单、Tally UDP 与重连重发、脚本宿主、警报分层绘制、设置对话框 16 页与 AppSettings 控件往返 |
| `mixvera_media_tests` | 屏幕采集出帧、窗口枚举、采集画面合成非黑、七种标题样式出帧、竖屏字幕尺寸、倒计时/比分详情、绿幕与蓝幕抠像、抠像合成到底层场景、叠加层像素合成、Fly/Cube 转场渲染、标题包装出帧与 .NET 时钟格式、二维码结构、DataChangeIn 动画、文本更新保留动画时钟、混音总线的增益 / 静音 / 独奏与削波、44.1 kHz 重采样、回环 TCP 音频流、ffmpeg 录制文件可生成、录制文件含双声道 AAC 音轨（ffprobe 校验） |

## 当前边界

- 混音是**采样级求和**：没有每条总线的均衡 / 压缩 / 噪声门 / 限幅，也没有辅助发送与多总线路由；超过 0 dBFS 的信号会被硬削波
- DeckLink / AJA / Magewell 等采集卡需要厂商 SDK 与硬件，未实现
- 抠像是整幅色度键控：没有区域遮罩或 AI 抠像；光线复杂或半透明物体需要调相似度 / 平滑度 / 溢色
- 标题包装只读渲染常用子集：不渲染 GT 的 `Effect`（模糊 / 阴影）与 `DataFlags` 数据绑定，也不读取特效字幕、透明动画与在线标题；`.gtzip` 只支持 stored / deflated
- 浏览器输入依赖可见的 Edge 应用窗口；PowerPoint 输入依赖本机桌面版 Office
- NDI 输入要求系统已安装 NDI 5/6 Runtime；Mixvera 不捆绑、不下载运行库
- Web 控制器是明文 HTTP，没有 TLS；启用 LAN 时必须设置 Token，或只在本机监听
- 音频 DSP / 多总线路由、PTZ、Telestrator、Stinger 视频、数据源、硬件编码与多目的地推流不在本版范围
- 依赖外部 `ffmpeg.exe`，仓库不内嵌二进制；发布包可用 `scripts/package.ps1 -Ffmpeg <ffmpeg bin 目录>` 把它放进 `ffmpeg\bin\`

## 目录

```text
apps/mixvera          应用入口
src/mixvera/core      领域模型、工程序列化、事件总线、服务容器
src/mixvera/services  输入、切换、转场、音频、输出、回放、设备
src/mixvera/control   JSON-RPC 控制协议骨架
src/mixvera/engine    媒体引擎抽象（Stub）
src/mixvera/ui        Qt 界面、媒体采集与合成、录制、控制服务
translations          Qt .ts 源文件、编译后的 .qm 与资源清单
resources             内嵌图标等 Qt 资源
tests                 core / project / ui / media 测试
docs                  架构、设计、界面规格与使用说明
```

详见 [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)、[docs/DESIGN.md](docs/DESIGN.md)、[docs/UI-SPEC.md](docs/UI-SPEC.md) 与 [docs/DEMO.md](docs/DEMO.md)。

## 许可

第三方依赖与许可说明见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。
