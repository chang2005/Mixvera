# Changelog

**简体中文** ｜ [English](CHANGELOG.en.md)

## [0.9.1] — 2026-12-15

0.9.1 以 0.9 的混音总线为中心向外补了四块：每输入 DSP 链喂六条总线（PGM + AUX 1–5）、带真实 alpha 的 Stinger 转场、VISCA over IP 的 PTZ、屏幕标注与命名数据源、硬件编码器与多目的地推流，以及标题 `Effect` 渲染与区域抠像。全部基于 Qt / ffmpeg / Win32，没有引入厂商 SDK、ONVIF 协议栈或 CEF。

### 新增

- **每输入音频 DSP**（`ui/media/audio_dsp.{hpp,cpp}`）：固定顺序 高通 / 低通（12 dB/倍频程）→ 四段参数均衡（RBJ 双二阶，±18 dB，Q 0.2–8）→ 噪声门（向下扩展器，5 ms 起控）→ 压缩器（6 dB 软拐点，1:1–20:1，0–24 dB 补偿）→ 等功率声像 → 推子。双二阶与包络状态按输入常驻，跨块保持连续，可变帧数不会打断滤波器；参数在每个 20 ms 块内平滑，推子与均衡调整都不产生 zipper 噪声
- **六条总线**（`core::AudioBus`）：`mixerMask` 的 bit0 是 PGM 主总线，bit1–5 是 AUX 1–5。每个输入在调音台条带的 PGM / AUX 路由行送入任意组合；AUX 为推子后、主推子前，在发送机架上各有独立电平与静音。`AudioEngine::openBusFeed()` 给每个消费者独立回环端口，因此录制与每个推流目标可以取不同总线
- **主总线限幅**：每条总线一个 −0.5 dBFS 的零延迟反馈式峰值限幅器。没有前瞻——前瞻会让混音相对画面延迟
- **计量**：每通道推子前 / 推子后峰值与 RMS、压缩器增益衰减，以及每条总线一个峰值表
- **设置 → 音频 DSP**（第 11 页）：处理链顺序、滤波器斜率、均衡范围、噪声门与压缩器行为、总线规则与录制来源总线选择
- **调音台条带 DSP 与路由**：`DSP` 按钮打开该通道的编辑器，PGM / AUX 行完成路由
- **Stinger 转场**（`ui/media/stinger_transition.{hpp,cpp}`）：新增 `TransitionKind::Stinger` 与 `StingerSlot`（片段路径、切入点毫秒、音频模式、时长）。片段有自己的 RGBA 解码器——已有 provider 把 BGRA 读成 `RGB32` 会丢 alpha；黑底按亮度键控转透明并带柔和过渡，因此导出的普通 RGB 片段也能用。切入发生在与 AUTO 同一个 `tick()` 内，沿用单一 `position` 时钟，不另起定时器。片段音频可选静音或播放
- **PTZ（VISCA over IP）**（`ui/media/visca_client.{hpp,cpp}`、`services/ptz_service.{hpp,cpp}`、`ui/ptz_dialog.{hpp,cpp}`）：UDP 52381 的 8 字节报文头，序号由摄像机回显；同时只有一条命令在飞，1 s 超时、3 次重试，按住的重复命令去重。8 向平移 / 俯仰、变焦、对焦、回中与 6 个预置位（随工程保存）。入口在 `工具 → PTZ 控制…`（`Ctrl+Alt+P`）与输入条右键菜单
- **屏幕标注**（`ui/media/telestrator.{hpp,cpp}`）：自由线、直线、箭头、矩形、椭圆与文字，笔画保存在归一化节目坐标里，因此画布、窗口或 PGM / PVW 互换后仍留在原位。舞台视图与外部输出把窗口坐标反算回画面坐标（黑边被拒绝）；笔画按时淡出，`工具 → 标注`（`Ctrl+Alt+T`）切换工具
- **数据源**（`services/data_source_service.{hpp,cpp}`、`ui/data_source_dialog.{hpp,cpp}`）：命名值从本地文件、HTTP GET 或字面量定时轮询，共用一个 tick，下限 250 ms。标题用 `{{name}}` 绑定；未知名字原样保留，让拼写错误可见；取数失败保留上一次有效值并标记过期。`ui/media/data_binding` 是标题 provider 读取的单向表
- **硬件编码器**（`ui/media/encoder_probe.{hpp,cpp}`）：进程内异步探测一次 `ffmpeg -encoders`，候选顺序 NVENC → QSV → AMF → libx264 → mpeg4，并用一个共享的参数构建器处理各编码器族认识的选项
- **多路推流目标**（`ui/media/stream_output.{hpp,cpp}`、`ui/stream_targets_dialog.{hpp,cpp}`）：每个目标独立 `QProcess`、写入线程、有界帧队列（丢最旧并计数），以及自己的分辨率、帧率、码率、编码格式、编码器与音频总线。健康度显示写入 fps、实际码率、丢帧与重连次数，断线指数退避重连；打不开的硬件编码器降级为 libx264 并把原因写进状态栏。协议 × 编码矩阵拒绝普通 RTMP 上的 HEVC
- **设置 → 推流目标**（第 13 页）：目标列表、逐目标编辑与协议 / 编码说明
- **标题 `Effect` 渲染**（`ui/media/title_effects.{hpp,cpp}`）：`Effect` 子树从丢弃改为渲染——模糊、阴影、发光、斜切，以及翻转。手写可分离卷积作用在预乘 ARGB 上，卷积前除以 alpha、之后乘回，边缘不会发暗。开销由子节点包围盒加特效外扩量界定，半径大于 8 时降采样计算，静态标题缓存结果，300 帧只算一次。未知 Effect 类型渲染子节点并只记一次日志
- **特效编辑器**：标题元素对话框新增特效页（类型、数量、颜色、偏移、角度），写出与包装文档相同的序列化形式
- **区域抠像**（`ui/media/chroma_region.{hpp,cpp}`）：`chromaRegionMode` = `full` / `rect` / `polygon`，`chromaRegionRect` 与 `chromaRegionPoints` 全部留在 `chroma` 前缀里，改参数不会重建采集设备。矩形模式收缩逐像素循环；多边形在参数变化时用 `QPainterPath` 光栅化成 1-bit 掩码，逐帧只查表。区域外像素逐字节不变
- **设置 → PTZ**（第 5 页）与 **设置 → 数据源**（第 6 页），设置对话框按固定顺序变为 20 页
- **工具菜单**：PTZ 控制…、标注与清除标注，全部可绑定快捷键

### 修复

- **Stinger 切入点与 `TransitionService::release()` 冲突**：旧代码用 0.5 阈值判定完成，切入点不在中点的片段会提前切换。`release()` 改用槽位的切入点，完成信号交给 stinger 自己发
- **送屏途中丢 alpha**：两条既有解码路径都丢 alpha，stinger 因此没有透明区域。stinger 自己的解码器向 ffmpeg 要 RGBA 并保留
- **只能整幅抠像**：需要在局部画面抠像的输入以前得先裁剪，区域抠像去掉了这个绕路
- **标题特效被丢弃**：使用 `Effect` 的包装渲染时缺模糊、阴影或发光；现在子树会渲染

### 变更

- `MixerPanel::setChannelLevels()` 是扩展而不是替换，0.9 的电平弹道保持不变
- `Project` 保持 `version: 1`：DSP、总线、stinger、PTZ、数据源与推流目标字段都是可选的，0.9 的工程照常载入
- 录制与推流改用 设置 → 音频 DSP 里选的总线，不再固定主总线
- 版本号升至 0.9.1；15 个测试目标全部通过

### 已知边界

- 不做前瞻限幅、真峰值与 EBU R128 响度；A–F 之外没有更多总线，每条总线也没有独立均衡 / 压缩
- 推子前 AUX 发送与带独立处理的监听混音未实现
- PTZ 只做 VISCA over IP：不支持 ONVIF、厂商 SDK 与串口 VISCA
- 标注不进入 MultiCorder 的干净录制；"每目标是否包含标注"留给后续版本
- 标题包装渲染 `Effect` 子树，但不实现完整的 `Layer.Composition` / `Storyboard.Animations` 动画引擎与 `DataFlags` 数据绑定
- HEVC 可用在 SRT / UDP / RTP，RTMP 下需启用增强 RTMP

### 测试

- 新增十个目标，共 15 个：`mixvera_title_effects_tests`、`mixvera_chroma_region_tests`、`mixvera_audio_dsp_tests`、`mixvera_audio_bus_tests`、`mixvera_encoder_probe_tests`、`mixvera_stream_targets_tests`、`mixvera_stinger_transition_tests`、`mixvera_visca_client_tests`、`mixvera_telestrator_tests`、`mixvera_data_sources_tests`
- `mixvera_new_services_tests` 改为断言 20 个设置页及其固定顺序
- `ctest --test-dir build/mingw` 报告 15/15 通过

## [0.9.0] — 2026-12-15

0.9.0 把音频从「只看电平」做成真正的混音总线：每个输入的 PCM 统一重采样到 48 kHz 立体声，按增益 / 静音 / 独奏求和，既送到监听设备，也随录制与推流写进文件。同时修掉了 0.8.0 发布包在别的电脑上缺 DLL 的问题。

### 新增

- **48 kHz 立体声混音总线**：`ui/media/audio_engine.{hpp,cpp}` 的 `AudioEngine`（进程级 `programAudioEngine()`）接受任意采样率 / 声道数 / 采样格式的 PCM，内部归一化为 float 后线性插值重采样到 48 kHz 立体声；每 20 ms 一个 tick 求和、乘主增益、`±1.0` 削波后输出 Int16，总线始终连续（无输入时输出静音），因此音轨与视频轨等长
- **带音频录制与推流**：`RecordingOptions::audioPort` 让 `Recorder` 在 rawvideo stdin 之外再开一路 `-f s16le -ar 48000 -ac 2 -i tcp://127.0.0.1:PORT`，编码 AAC 192 kbps；`-an` 只在未启用音频时出现
- **每消费者独立音频通道**：`AudioEngine::openProgramFeed()` / `closeProgramFeed()` 为每次录制、每次推流各开一个回环端口，互不干扰；停止时先关音频通道再关 stdin，ffmpeg 才能写完容器（否则文件为 0 字节）
- **音频来源接入**：`MediaAudioTap` 用 `QAudioBufferOutput` 从 `QMediaPlayer` 取解码后的 PCM（媒体文件 / 视频列表 / 视频延迟），player 自带的 `QAudioOutput` 保持 0 音量避免二次出声；`DeviceAudioCapture` 用 `QAudioSource` 采集设备，摄像头输入会自动接入采集卡 / 摄像头的音频设备
- **调音台实时电平**：每个通道条新增峰值表，主输出新增推子与静音按钮；电平弹道为 150 ms 峰值保持 + 每 tick 6 dB 回落
- **设置 → 音频输出**：新增「PROGRAMME BUS」卡片（主增益、主静音、是否把混音写入录制与推流），设备卡片文案改为「监听播放混音总线」
- **工程与设置持久化**：`ProjectOutputs::audioBitrateKbps`、`AppSettings::masterGainDb / masterMuted / recordAudio` 随工程与设置保存

### 修复

- **发布包缺 DLL**：0.8.0 的便携包依赖 exe 旁边的 MinGW 运行时，拷到没有装 Qt / MinGW 的电脑上会报「无法启动此程序」。现在 `Mixvera.exe` 用 `-static-libgcc -static-libstdc++` 静态链接运行时，导入表里不再有 `libgcc_s_seh-1.dll` 与 `libstdc++-6.dll`
- **别机 Qt 插件被劫持**：目标机器若装过别的 Qt 程序，其 `QT_PLUGIN_PATH` 会让 Mixvera 加载版本不符的 `qwindows.dll` 而闪退。打包时写入 `qt.conf`（`Prefix = .` / `Plugins = .`），`main()` 在构造 `QApplication` 前也会把 `QT_PLUGIN_PATH` 指回程序目录
- **缺插件时给出可读提示**：找不到 `platforms\qwindows.dll` 时不再被 Qt 静默中止，而是弹出对话框说明「要解压整个文件夹，不能只拷 exe」并列出查找路径；`--screenshot` 等自动化模式改为写 stderr 并返回 1，避免打包脚本卡在无人可见的模态框上
- **ffmpeg 定位不依赖 PATH**：新增 `findFfmpeg()`，依次尝试 `MIXVERA_FFMPEG`、程序目录下的 `ffmpeg.exe` / `ffmpeg\bin\ffmpeg.exe` / `bin\ffmpeg.exe`，最后才回落到 PATH；录制、推流、DVD、MultiCorder 与流输入共用这一处查找
- **监听文案**：音频设置页不再声称「只监听所选输入」，改为播放混音总线

### 变更

- 移除 `AudioMonitor`（单设备环回）与对应的设置项语义，由 `AudioEngine` 的监听输出取代
- 调音台底部提示与音频页说明改为描述混音总线，而不是「音频未混入输出」
- `scripts/package.ps1` 重写：生成 `qt.conf`、可选随包附带 ffmpeg（`-Ffmpeg <dir>`）、复制中英文文档，并在打包后用「只有系统目录的 PATH + 清空 Qt 插件变量」启动一次截图冒烟测试，失败即中止打包
- 版本号升至 0.9.0

### 已知边界

- 混音是采样级求和：没有 EQ / 压缩 / 噪声门 / 限幅，也没有辅助发送与多总线路由；超过 0 dBFS 直接削波
- 音频设备采集只取所选设备的前两个声道，不做通道映射

### 测试

- `mixvera_media_tests` 新增四项：混音总线的增益 / 静音 / 独奏与削波、44.1 kHz 重采样、回环 TCP 音频流、录制文件含双声道 AAC 音轨（`ffprobe` 校验 `channels=2`）
- 五个测试目标全部通过

## [0.8.0] — 2026-12-02

0.8.0 补齐 0.7 中仍以占位形式出现的输入来源、设置页与输出能力：DVD、NDI、流 / SRT、即时回放、PowerPoint、虚拟演播室、网页浏览器 / 视频通话 / Zoom 现在都有可运行后端；MultiCorder、SRT 推流、Web 控制器、Tally、脚本、触发器、警报、音频监听与解码器 / 性能设置全部接入主窗口。没有引入 Qt HttpServer / WebSockets 或任何厂商 SDK。

### 新增

- **Input Select 全部类别可用**：类型列表 21 项全部可创建，包括 DVD、NDI、流 / SRT、即时回放、PowerPoint、虚拟演播室、网页浏览器、视频通话与 Zoom；每类都有独立设置页、必填校验与输入条名称
- **流 / SRT 输入**：`FfmpegVideoProvider` 通过 `QProcess` 拉取 RTSP / SRT / RTMP / UDP / HTTP，rawvideo BGRA 管道，支持解码帧率、断线重连与硬件加速参数；`Recorder` 反方向输出时按 URL 选择 mpegts（SRT / UDP / RIST）、RTSP 或 FLV
- **NDI 输入**：`ndi_runtime` 从 NDI 5/6 Runtime 标准路径、`MIXVERA_NDI_RUNTIME` 或 `NDI_RUNTIME_DIR` 动态加载 `Processing.NDI.Lib.x64.dll`，实现源发现与接收；支持 BGRA / BGRX / UYVY，未安装运行库时显示占位而不是崩溃
- **DVD 输入**：ffmpeg `dvdvideo` 读取 ISO / VIDEO_TS，循环与首标题播放；**PowerPoint 输入**：PowerShell COM 将幻灯片导出为 PNG，按间隔轮播并缓存；**虚拟演播室**：摄像头 + 内部抠像 + 背景图 + 缩放；**网页浏览器 / 视频通话 / Zoom**：Edge `--app` 窗口 + Win32 `PrintWindow` 客户区捕获
- **即时回放**：进程级 JPEG 环形缓冲（10 fps、最长 30 秒 / 300 帧、960×540、质量 76）；`ReplayProvider` 按秒数、速度与循环回放，输入条双击或「Reset」取新片段
- **MultiCorder**：页脚「多路录制」打开 `MultiCorderDialog`，勾选输入、选择文件夹；每个输入独立 `Recorder`，按 tick 提交各自画面，文件名含输入名、时间戳与编号
- **设置页全部落地**：选项（输入默认值、自动加入场景 / 预览、PlayList / MultiCorder 说明）、性能（预览 / 缩略图帧率）、解码器（自动 / 软件 / D3D11VA / CUDA / DXVA2 / Quick Sync，NDI 运行库状态）、音频输出（输入 / 输出设备、监听、电平）、网络控制器（端口、LAN、Token、远程页面）、Tally 灯（UDP / TCP / 串口、测试）、触发器（规则表）、脚本（JavaScript 编辑器与运行）、警报（文字、时长、层、颜色、测试）
- **Web 控制器**：基于 `QTcpServer` 的轻量 HTTP/1.1 服务，提供 `/api/status`、`/api/cut`、`/api/auto`、`/api/input/<name>`、`/api/transition/<name>`、`/api/snapshot`、`/api/alert` 与触屏遥控页；支持 `?token=` 与 `Authorization: Bearer`，可选 LAN 监听
- **Tally**：UDP / TCP / 串口输出 `PROGRAM <name>`、`PREVIEW <name>`、`CLEAR`；状态变化去重，重连后立即重发当前 PROGRAM / PREVIEW 状态
- **脚本与触发器**：`QJSEngine` 暴露 `mixvera.cut/auto/preview/setTitle/overlay/snapshot/record/stream/alert/log/status`；`AppSettings` 的触发器规则把 `program.changed`、`preview.changed`、`recording.started/stopped`、`streaming.started/stopped`、`input.added`、`replay.started` 映射到命令
- **警报叠加**：`AlertOverlay` 按警报层（1 = 顶部，4 = 底部）绘制淡出横幅，可由设置测试、脚本、触发器或 Web 遥控触发
- **音频监听**：`AudioMonitor` 将所选输入设备以 20 ms PCM16 泵送到输出设备，支持音量与开关；电平表跟随「音频输出」页选择的输入设备
- **应用设置持久化**：`AppSettings` 统一保存输入默认值、性能、解码器、音频、Web、Tally、触发器、脚本与警报；主窗口启动时应用，设置对话框确定后立即重启相关服务；设置 JSON 导出 / 导入包含全部应用设置
- **MultiCorder 干净录制**：每个输入录制独立渲染的干净画面，不含节目叠加、警报横幅与淡黑
- **SRT 地址拼接**：`srt://` / `rist://` 的密钥按 `streamid=` 查询参数追加，UDP / RTP 忽略密钥，RTMP 类才追加路径段
- **构建与测试**：新增 `mixvera_new_services_tests`（AppSettings JSON 往返 / 夹紧、ReplayBuffer、Web 控制器 HTTP 与鉴权、Tally UDP 与重连重发、脚本宿主、警报分层绘制、设置对话框 16 页与 AppSettings 控件往返）；Input Select 测试改为断言全部 21 类可用、Stream / 浏览器描述符与参数

### 变更

- `find_package` 移除 `Qt6::HttpServer`；Web 控制器改用 `Qt6::Network`，避免依赖本机缺失的 Qt WebSockets
- `ScriptRunner` 显式设置 `QJSEngine::CppOwnership`，修复无父对象时引擎析构重复释放导致的堆损坏
- `MainWindow` 统一 `applyAppSettings()`：预览帧率、缩略图帧率、自动加入 / 预览、Web / Tally / 音频监听、解码器设置即时生效；解码器变化时自动重启流 / DVD 输入；关闭时停止 MultiCorder、监听、Web 与 Tally
- 流 / DVD 输入在进程结束时尊重「循环」设置：关闭循环不再自动重启；等待首帧期间显示占位说明而不是黑屏
- Web 遥控状态列出全部输入（含场景）；网络控制器设置页显示真实局域网 IPv4 地址
- 版本号升至 0.8.0；翻译源文本 966 条

### 已知边界

- NDI 需要用户自行安装 NDI 5/6 Runtime；未安装时只显示占位。DeckLink / AJA / Magewell 仍需要厂商 SDK 与采集硬件，未在本版实现
- 浏览器输入依赖 Microsoft Edge 与可见的应用窗口；窗口最小化或关闭会停止画面
- PowerPoint 输入依赖本机桌面版 PowerPoint COM 导出；无 Office 时显示错误
- 音频监听、MultiCorder、SRT 推流已通过构建与单元测试，但未在真实采集卡 / 推流服务器上做长时间压测
- 完整音频引擎 / DSP / 总线、PTZ、Telestrator、Stinger、数据源、硬件编码与多目的地推流仍不在本版范围

### 测试

- 五个测试目标全部通过：`mixvera_core_tests`、`mixvera_project_tests`、`mixvera_ui_smoke_tests`、`mixvera_new_services_tests`、`mixvera_media_tests`
- 截图：`docs/demo/mixvera-0.8-workspace-zh.png`、`mixvera-0.8-input-stream-zh.png`、`mixvera-0.8-input-browser-zh.png`、`mixvera-0.8-settings-web-zh.png`、`mixvera-0.8-settings-tally-zh.png`、`mixvera-0.8-settings-activators-zh.png`、`mixvera-0.8-settings-scripting-zh.png`

## [0.7.0] — 2026-12-02

0.7 落地一批可测试的本地导播功能：四种新输入、每输入效果、PlayList、录制设置、第二屏输出、MultiView、逐层叠加设置、预设工作流与可配置快捷键。

### 新增

- **Photos 输入**：扫描文件夹中的图片，支持幻灯片间隔、循环与随机顺序；`PhotosProvider` 在输入条显示 `Photos i/n · folder`
- **Image Sequence 输入**：按 fps 播放文件夹中的编号帧，支持循环；`ImageSequenceProvider`
- **Video Playlist 输入**：多文件顺序 / 循环 / 随机播放，`EndOfMedia` 自动下一段；`VideoPlaylistProvider`
- **Video Delay 输入**：文件源 + 0–60 秒延迟队列（上限 900 帧），循环解码；`VideoDelayProvider`
- **每输入效果**：平移、缩放、旋转、镜像、四边裁剪、圆角边框、亮度 / 对比度 / 饱和度 / 色相 / 伽马 / 锐化与分类；`input_effects` 在抠像之后、场景合成之前应用，`fx*` / `category` 参数随工程保存
- **PlayList**：`PlaylistDialog` 编辑可用输入与播放顺序，每项独立时长和转场，支持循环 / 手动 / 每项清叠加；页脚 `PlayList`、`Ctrl+L`、Output 菜单的下一项 / 上一项 / 停止
- **录制设置与信息**：`RecordingOptions` 支持 MP4 / MKV 容器、500–100000 kbps 码率与容错 MP4（fragmented）；设置 → 输出可配置；`RecordingInfoDialog` 实时显示状态、文件、时长、大小、格式、画布与最近错误
- **External Output**：`ProgramOutputWindow` 在指定显示器无边框全屏输出节目，支持总在最前与隐藏光标；页脚 `External`、`Ctrl+E`、Output 菜单同步
- **MultiView**：`MultiviewWindow` 顶部 Program / Preview，下方最多 8 个输入网格；`View → MultiView` 开关，窗口可见时按 tick 刷新
- **逐层叠加设置**：`OverlayLayer` 增加全屏 / 画中画、几何、不透明度、平移 / 缩放 / 旋转、边框宽度 / 圆角 / 颜色与自动隐藏时长；`OverlaySettingsDialog` 编辑 4 层；`Compositor::applyOverlays` 按 PIP 矩形、变换、透明度和边框绘制
- **Preset Manager**：最近 10 个预设、打开上次预设、预设文件夹、窗口标题脏标记、关闭时保存 / 丢弃 / 取消、打开时逐项定位缺失媒体；会话仍自动保存到 AppData，用户预设只在显式保存时写回
- **可配置键盘快捷键**：`ShortcutBinding` 操作注册表覆盖 17 个动作；设置 → 快捷键可编辑、查找、恢复默认；`OK` 前检测重复按键；绑定存 `QSettings`
- **主界面重排**：顶栏改为预设快捷操作（新建 / 打开 / 另存为 / 最近）、工程名与场景 / 调音台 / 设置 / 全屏 / REC / STREAM；中央转场列改为 164 px，新增快速播放、硬切、自动、淡入淡出 / 混合 / 划像 / 立方缩放 / 缩放 / 飞入、FTB、四个转场槽与横向 T-Bar；输入条改为 208×190 卡片，增加关闭、快速播放、硬切、循环、叠加层 1–4、音频静音与属性入口；页脚排列添加输入 / 录制 / 外部输出 / 推流 / 多路录制 / 播放列表 / 叠加 / 快照
- **Input Select 重做**：添加输入改为「左侧类型列表 + 右侧设置页 + 抠像 / 输入效果页签」；覆盖视频、摄像头、屏幕 / 窗口采集、图片、照片、图片序列、视频播放列表、视频延迟、标题、纯色、测试图案；DVD、NDI、流 / SRT、即时回放、PowerPoint、虚拟演播室、网页浏览器、视频通话、Zoom 当时以灰色占位列出并说明未实现原因（0.8 起全部可用）；视频页支持最近文件、Alpha 通道、隔行扫描、数量（1–99）与清除；新增文件在场景中批量创建并自动生成不重复名称
- **设置分类重排**：设置改为显示 / 输出 / I / SRT / 选项 / 性能 / 解码器 / 录制 / 外部输出 / 音频 / 音频输出 / 网络控制器 / Tally 灯 / 快捷键 / 触发器 / 脚本 / 警报 / 关于；页脚加入导入… / 导出… / 默认值、状态提示与「显示高级设置」；显示页提供总线颜色预览与输入尺寸说明，录制 / 外部输出 / 输出页拆分，未实现分类给出明确说明
- **输入条快捷操作**：快速播放调用新 `SourceProvider::restart()` / `Compositor::restart()`，媒体文件、照片、图片序列、视频播放列表与视频延迟均可从头重播；循环与音频静音直接写回工程；叠加层 1–4 按钮按当前工程叠加配置显示已分配状态
- **翻译**：`lupdate` 后 776 条源文本全部完成中文翻译，覆盖新输入、PlayList、录制、外部输出、MultiView、叠加设置、预设、快捷键、Input Select 与设置分类
- **文档与截图**：更新 `README.md`、`CHANGELOG.md`、`docs/ARCHITECTURE.md`、`docs/DESIGN.md`、`docs/UI-SPEC.md`；新增 `docs/demo/mixvera-0.7-workspace-zh.png`（中文工作区、转场列 / 输入条 / 页脚）、`docs/demo/mixvera-0.7-input-select-zh.png`（Input Select 类型列表）与 `docs/demo/mixvera-0.7-settings-shortcuts-zh.png`（快捷键编辑页）

### 变更

- `InputKind` 扩展为 17 种；`OverlayLayer` 增加逐层字段；`Project` 增加 `Playlist` 与录制 / 外部输出选项；工程 JSON 保持向后兼容（旧字段缺省补默认值）
- 保存语义拆分：`writeSession()` 始终写会话文件；`savePreset()` 才写用户预设并清除脏标记；`Ctrl+S` 在未命名工程上转为另存为
- `Compositor::providerParams()` 剔除 `chroma*`、`fx*` 与 `category`，调参不重建采集源；`applyOverlays` 由固定全屏改为按层几何与变换
- 快捷键由硬编码 `QShortcut` 改为 `QAction` 注册表，菜单自动显示当前绑定
- 版本号升至 0.7.0

### 修复

- **AUTO 转场结束闪回旧画面**：`MainWindow::tick()` 原先先采样 / 渲染节目与预览，再检查 AUTO 是否完成并 `take()`；转场结束的那一帧仍显示旧节目，下一帧才切到新节目。现在先推进 AUTO、在到达终点时完成 `take()` 并重置转场位置，再采样两条总线，保证结束帧立即属于新节目；新增 UI 回归测试在 AUTO 后每 ~2 ms 读取 `programStage` 中心像素，断言首次出现蓝帧后不再出现旧画面
- 快速播放原先无法重播已结束的媒体；`restart()` 对媒体文件、照片、图片序列、视频播放列表与视频延迟分别重置播放位置 / 时钟 / 帧索引，且不会重建采集源
- 输入条循环 / 音频 / 叠加层按钮此前只能显示状态；现在会写回 `loop`、`muted` 与叠加层分配并持久化工程

### 测试

- `mixvera_project_tests`：叠加层 PIP / 透明度 / 变换 / 边框 / 自动隐藏字段往返；PlayList 与录制 / 外部输出选项往返；未知输入与缺失媒体清理
- `mixvera_media_tests`：叠加 PIP 只覆盖目标矩形、50% 不透明度混色、白色边框、缩放露出底层；Photos / ImageSequence / 输入效果 / 录制选项
- `mixvera_ui_smoke_tests`：快捷键动作存在且可经设置对话框编辑；预设加载、修改标记、`Ctrl+S` 写回并清除标记；AUTO 结束后节目画面不再闪回旧帧；Input Select 类型数量、数量控件、Alpha / 隔行参数、标题页签与未实现分类的禁用行为
- 四个测试目标全部通过（core / project / ui smoke / media）

## [0.6.0] — 2026-11-25

0.6 落地**竖屏 / 显示模式、蓝绿幕抠像、字幕叠加与标题包装**。0.5 的叠加层、转场与标题全部沿用。

### 新增

- **竖屏 / 方形画布**：设置 → 视频新增 `1080 × 1920`（Portrait FHD）、`720 × 1280`（Portrait HD）、`1080 × 1080`（Square）预设；`--canvas WxH` 启动参数；画布尺寸同步到合成器与所有标题渲染，录制、推流与快照使用同一尺寸
- **显示模式**：设置 → 视频的画布卡片新增「显示模式」下拉（横屏 / 竖屏），与预设、宽高、像素比联动——方形画布切换模式时自动展开为 16:9；「视图 → 横屏模式 / 竖屏模式」互斥切换，`--mode landscape|portrait` 可在启动时指定
- **蓝 / 绿幕抠像**：输入级实时色度键控，颜色支持绿幕、蓝幕与任意自定义色，参数为相似度 / 平滑度 / 溢色抑制；添加输入对话框新增「CHROMA KEY」面板，输入条右键「抠像」可快速切换关 / 绿幕 / 蓝幕；设置随工程保存
- **抠像管线**：在每一帧采集之后、进入场景合成之前完成，输出预乘 ARGB；叠加层、转场、录制、推流与快照都得到抠像后的画面
- **字幕条样式**：标题新增「字幕条」——底部安全区半透明底板、居中自动换行文字、强调色下划线，竖屏画布下按宽度缩放并贴底
- **滚动字幕样式**：底部滚动条，文字从右向左无缝循环，速度 20–800 px/s 可调
- **字幕文案切换**：字幕 / 滚动字幕输入可存多行预置文案，输入条右键「设置字幕文字…」「下一句」「上一句」「清除字幕」实时切换
- **画布感知标题**：`SourceProvider::setCanvasSize(QSize)` 把画布尺寸下发给全部标题，字体、边距、卡片与滚动速度按画布宽度缩放
- **标题包装**：添加输入 → 标题新增第七种样式「标题包装」。可读取 `.gtzip`（zip 内 `document.xml` + `resources.xml`）、未压缩的包装目录，以及散装 `.xaml` 包装文档；UTF-8 BOM 与声明不一致、缺省 `Color`、缺省 `Duration` 等常见模板写法都能容忍
- **元素渲染**：`Composition` / `Layer` / `Rectangle` / `Ellipse` / `Triangle` / `RightTriangle` / `TextBlock` / `Image` / `Ticker` / `QRCode`；画笔支持 `Solid` / `LinearGradient` / `RadialGradient` / `Transparent` / `Bitmap`，渐变按 `StartPoint` / `EndPoint` 与色标位置绘制，缺省颜色按透明处理
- **几何**：`Dimensions` / `Location` / 圆角 / 描边 / `Opacity` / `Visible`；`Transform Rotate="x,y,z"` 取 z 分量（弧度，>6.5 视为角度）；图片 `Stretch` / `SizeMode="Stretch"` 映射为铺满，其余按等比适配
- **Storyboard 动画**：入口（`Type=""`）、`TransitionOut`、`DataChangeIn` / `DataChangeOut`；动画类型 Fade / Fly / Reveal / Expand / ZoomFade / Zoom / Bounce / Rotate（90°），支持 Direction（四方向与四角）、Delay、Duration（缺省 0.5 s）、Reverse 与 cubic / linear 缓动；容器与叶子都参与透明度、位移、缩放、旋转与揭示裁切
- **Ticker 滚动字幕**：递归读取模板中最宽的 TextBlock 作为滚动文本；Direction 为 top / bottom / up / down / vertical 时整条旋转 −90° 沿竖条滚动，其余按水平左右滚动
- **时钟与倒计时**：`{0:...}` 字段支持 .NET 自定义格式子集（`H/h`、`m`、`s`、`f/F`、`t/tt`、`d/M/y`、引号 / 转义字面量与 `%`）；倒计时取 `|` 后的格式段（如 `{0:4:00PM|mm:ss}`），`tt` 为空时不再留下尾随空格
- **二维码**：`QRCode` 使用真实 ISO/IEC 18004 字节模式编码（纠错等级 M、版本 1–10、Reed–Solomon、格式 / 版本 BCH、8 种掩码惩罚选择、4 模块静区）；空内容绘制红色 `QR` 占位
- **竖屏包装**：3412×1920 竖屏艺术板按高度缩放并居中裁切到竖屏画布，1080×1920 包装按宽度适配
- **标题元素编辑**：添加输入对话框「Elements…」打开 `TitleElementDialog`，列出包装中的文本 / 图片 / 颜色元素并逐项覆盖；覆盖写入 `titleText:<元素>` / `titleColor:<元素>` / `titleImage:<元素>`，随工程保存
- **命名标题预置**：每个包装可存 10 组命名快照（文本、颜色、图片全覆盖）；输入条右键「保存标题预置…」「上一个 / 下一个标题预置」「删除标题预置」，切换时写入 `titlePresetChanged` 时间戳并播放包装的 `DataChangeIn` 动画
- **原地更新**：`TitleProvider::update()` 在文本、颜色、图片、预置变化时保留入场动画、滚动字幕与包装时钟；只有样式或包装文件变化才重建 provider
- **演示素材与截图**：`docs/demo/studio-background*.png`、`docs/demo/chroma-presenter*.png`（自绘素材）；`title-package-landscape.xaml`、`title-package-portrait.xaml` 及同名 `.mixvera.json`；截图 `mixvera-0.6-zh-portrait-chroma.png`（1080×1920 中文竖屏、绿幕抠像 + 字幕条）、`mixvera-0.6-en-blue-ticker.png`（1920×1080 英文、蓝幕抠像 + 滚动字幕）、`mixvera-0.6-landscape-package.png`、`mixvera-0.6-portrait-package.png`（1080×1920 竖屏包装）与 `mixvera-0.6-settings-display-zh.png`
- 文档：更新 `README.md`、`docs/DESIGN.md`、`docs/UI-SPEC.md`、`docs/ARCHITECTURE.md`

### 变更

- `Compositor::sync()` 把画布尺寸传给每个 provider；抠像参数（`chroma*`）不参与 provider 重建判定，调参时采集源不重启
- `Compositor::refresh()` 对支持的输入统一应用抠像，`detail()` 追加键控信息
- 标题样式由四种扩展为七种：全屏 / 下三分之一 / 倒计时 / 比分牌 / **字幕条** / **滚动字幕** / **标题包装**；包装样式下字幕行改称「字幕文案」，逐句操作改称「上一句字幕 / 下一句字幕 / 清除标题文字」
- `SourceProvider::update()` 与 `Compositor::sync()`：文本、颜色、图片、预置变化时原地更新，成功时只替换 descriptor，不重启采集
- `TitlePackage::render()` 增加 `dataChangeSeconds` 参数；新增公开助手 `titlePackageClockText()`，测试可用固定时间求值
- 翻译规模 351 → 448 条，新增竖屏、显示模式、抠像、字幕、包装与预置文案，全部完成
- 版本号升至 0.6.0；窗口标题与关于对话框更新

### 测试

- `mixvera_media_tests`：竖屏画布下字幕条与滚动字幕出帧且尺寸正确、绿幕与蓝幕抠像、抠像图像在场景中正确露出下层、六种内置标题样式与包装出帧、.NET 时钟格式（`HH:mm`、`hh:mm tt`、倒计时 `|` 段）、二维码结构（21×21、三个定位符、中文扩容、超长内容为空）、DataChangeIn 开场动画、文本更新保留动画时钟
- `mixvera_ui_smoke_tests`：竖屏画布切换并回写工程、字幕「下一句 / 上一句」轮换、抠像参数经添加输入对话框往返、标题预置保存 / 上一个 / 下一个 / 删除的参数快照与清理
- 四个测试目标全部通过（core / project / ui smoke / media）

## [0.5.0] — 2026-11-25

0.5 落地四路下游叠加层、Fly / Cube 转场、标题预置（下三分之一 / 倒计时 / 比分牌）与快照。

### 新增

- **四路下游叠加层（Overlay 1–4）**：总线顺序为转场之后、FTB 之前；每层可指定任意输入（含场景），场景以透明背景渲染；页脚 `OVERLAY 1–4` 按钮点击开关、右键换输入；输入条右键「叠加层」子菜单；一个输入同时只占一层；删除输入自动清层；随工程 JSON 保存与恢复
- **预览叠加**：页脚 `PVW OVL` 复选框，预览监视器可显示叠加结果
- **Fly / Cube 转场**：转场栏扩展为 2×3 六种；飞入为双卡片缩放旋转飞行，立方体为带明暗渐变的水平立方旋转
- **标题四种样式**：全屏（原有）、下三分之一（主标题 + 副标题 + 强调色条）、倒计时（大号 `MM:SS` + 进度条 + 归零变红）、比分牌（赛事名 + 主客队比分）；`AddInputDialog` 标题页新增样式、副标题、倒计时长度、赛事、队名与比分字段
- **标题实时控制**：输入条右键「标题控制」——倒计时开始 / 暂停 / 重置（真实时钟，`countdownEnd` 时间戳随工程保存）、主客队得分 ±1
- **快照**：页脚按钮、输出菜单与 `Ctrl+Shift+P`，把当前节目输出（含叠加与 FTB）保存为时间戳 PNG 到录制目录
- 文档：`README.md`、`docs/DESIGN.md`（0.5 增量表）、`docs/UI-SPEC.md` 更新；新增截图 `docs/demo/mixvera-0.5-*.png`

### 变更

- `TransitionKind` 增加 `Fly` / `Cube`，JSON 键 `fly` / `cube` 往返
- `Project` 增加恒为四条的 `overlays` 数组；加载时清理已不存在的输入引用
- `Compositor::renderScene` 支持透明背景，供叠加层复用
- 标题输入的运行参数（倒计时 end/remaining/paused）在属性对话框中保留不被覆盖
- 翻译规模 305 → 351 条，新增叠加层、标题样式与快照文案，全部完成
- 版本号升至 0.5.0；窗口标题与关于对话框更新
- QSS 新增 `overlayButton` / `footerCheck` 样式（三主题 token 驱动）

### 测试

- `mixvera_project_tests`：Fly / Cube 键往返、叠加层 JSON 往返与失效输入清理
- `mixvera_media_tests`：四种标题样式出帧且非空、倒计时 / 比分 `detail()`、叠加层像素合成（开 / 关）、Fly / Cube 转场渲染
- `mixvera_ui_smoke_tests`：叠加层按钮选输入后点亮、快照按钮写 PNG
- 四个测试目标全部通过（core / project / ui smoke / media）

## [0.4.0] — 2026-11-25

主题、调音台与设置界面的完整设计；采集、合成、切换与输出沿用 0.3。

### 新增

- **三套主题**：`Charcoal`（炭灰 + 橙色强调，默认）、`Yami`（蓝灰 + `#284CB8`）、`Daylight`（浅色高对比）
- **token 化样式表**：47 个 `Palette` token 驱动一份 QSS 模板（`theme_stylesheet.hpp`）与全部自绘控件；不再有散落的颜色字面量
- **主题实时预览**：设置 → 常规的三张主题卡片带缩略图，选中即应用到主窗口，取消恢复原主题
- **主题选择入口**：`--theme`、`MIXVERA_THEME`、`QSettings ui/theme`；支持 `daylight`/`light` 别名
- **调音台重做**：通道条（编号、名称、dB、竖向推子、`M`/`S`）、双电平平段主表、刻度与峰值保持、双击复位 0 dB、水平滚动
- **独奏**：`AudioChannelState::solo` 与 `audio/solo_changed`；非独奏通道条变暗，头部显示 `SOLO n`
- **设置界面重做**：左侧分类导航 + 六个分页（常规、视频、音频、输出、快捷键、关于）；主题、语言、恢复会话、画布、ffmpeg、RTMP 全部集中于此
- **跟随系统语言** 与 **启动时恢复上次会话** 成为真实设置
- **图标**：自绘 `chevron-down` / `chevron-up` / 浅色版 `check` SVG，用于下拉框、微调框与复选勾选
- **截图 CLI**：`--theme`、`--show-mixer`、`--no-restore`、`--settings-screenshot`、`--settings-page`
- 文档：新增 `docs/DESIGN.md`；`docs/UI-SPEC.md` 补充 0.4 主题/混音器/设置的映射

### 变更

- 默认工程中测试图案与纯色输入启用音频，首次启动调音台即有两条真实通道
- 翻译规模 213 → 305 条，新增主题名/描述、混音器与设置页文案，全部完成
- 版本号升至 0.4.0；窗口标题更新
- 关于对话框补充 Qt、编译器、平台、许可信息

### 修复

- QSS 模板中的占位符残留与强调色上的深色文字对比度
- `QDialogButtonBox` 先 polish 后命名导致「确定」按钮未被主按钮样式覆盖（改为命名后 unpolish/polish）
- 设置窗口截图后进程不退出（截图后显式 `close()` 再 `quit()`）
- 推子槽在 Daylight 主题下对比度不足（改用 `borderStrong` 与内描边）
- 电平表顶端刻度被裁切、`M`/`S` 文字过暗

### 测试

- UI smoke 新增主题用例：三套样式表非空、无残留 `{{token}}`、彼此不同、键别名正确、`daylight` 应用到主窗口
- 四个测试目标全部通过（core / project / ui smoke / media）

## [0.3.0] — 2026-11-25

简体中文界面 + 工作区重排。采集、合成、切换与输出能力沿用 0.2。

### 新增

- **简体中文**：213 条界面文案全部翻译；`QTranslator` 从内嵌资源 `:/i18n/mixvera_zh_CN.qm` 加载
- **语言选择**：`设置 → 界面语言`、`--lang zh_CN`、`MIXVERA_LANG`、`QSettings ui/language`、系统语言五级回退
- **双监视器布局**：预览左 / 节目右，中央竖向转场列，底部横向输入条与功能栏
- **输入条**：190×164 缩略图卡片、PGM/PVW 标题色、PVW / PGM / 加场景 / 属性 / 移除快捷按钮，分类筛选与名称搜索
- **可收起面板**：场景与来源、调音台均可从顶栏或「视图」菜单显示/隐藏
- **配色**：`#1E2328` 背景、`#404B56` 转场面板、`#FF8C00` 预览、`#006400` 节目、`#293038` 页脚
- **翻译资源**：`translations/mixvera_zh_CN.ts`、`mixvera_zh_CN.qm`、`translations.qrc`
- `--lang` 命令行参数与 `--dump-ui` 中文控件树输出

### 变更

- 主窗口由「左侧场景/源 + 大 PGM/小 PVW + 右侧输入列表」改为「可收起场景栏 + PVW/转场/PGM 三联 + 横向输入条 + 页脚」
- 转场按钮改为 `硬切` / `自动` 上下排列，Fade / Wipe / Slide / Zoom 2×2 网格，T-BAR 改为竖向推子
- 监视器标题条改为纯色条：预览橙、节目绿，不再覆盖画面
- 调音台从底部横排改为右侧可收起竖排，通道条更紧凑
- 输入列表由 `QListWidget` 改为 `QScrollArea` + 自绘 `InputTile`
- 默认工程名称（Welcome / Camera 1 / Scene 1 等）随界面语言本地化
- 测试改为通过 `InputPanel::count()` 校验输入数量

### 修复

- `lupdate` 生成的 context 缺少 `mixvera::ui::` 命名空间，导致 `.qm` 能加载但界面不翻译；现已在 `.ts` 中补齐
- 中文界面下 QSS 复选框缺少对勾图标，新增 `resources/check.svg`
- 输入条在窗口缩小时横向滚动而不是压缩缩略图

### 测试

- 四个测试目标全部通过（core / project / ui smoke / media）
- UI smoke 覆盖新输入条结构、CUT/AUTO/T-BAR、监视器出帧、场景选择与界面录制

## [0.2.0] — 2026-11-24

第一个可用版本：真实采集、场景合成、转场与录制全部打通，按专业导播软件的界面惯例重做。

### 新增

- **真实输入**：屏幕采集、窗口采集、摄像头、图片、视频文件、标题、纯色、测试图案
- **场景与图层**：场景增删改复制；源列表显隐、上移/下移、移出场景；归一化图层几何
- **合成与转场**：`Compositor` 统一合成 PGM/PVW；Fade / Wipe / Slide / Zoom；AUTO 定时推进；T-BAR 手动推子；FTB
- **输入条**：实时缩略图、编号、类型、PGM/PVW/静音标记、右键菜单
- **输出**：ffmpeg 原始帧管道录制 MP4、RTMP 推流；REC/STREAM 计时胶囊；ON AIR 状态
- **音频**：真实输入设备电平表（RMS → dBFS），通道推子与静音
- **工程**：JSON 序列化、自动保存/恢复、`--project` 载入
- **界面**：蓝灰配色重制主题；深色对话框与滚动区；`--dump-ui` 控件树导出

### 变更

- 默认工程改为两个场景（测试图案 + 标题、纯色 + 半透明标题），PGM/PVW 指向 SCENE 1 / SCENE 2
- 移除 0.1.0 的模拟信号监视器与独立 MultiView 面板，改由真实采集与合成管线驱动
- `InputDescriptor` 增加 `params`、`items`、`hasAudio`、`volumeDb`、`muted`
- `TransitionKind` 增加 Slide / Zoom，移除 Stinger（无对应实现）

### 修复

- 场景列表程序化选中会再次触发 `currentItemChanged` 造成重建递归
- 场景属性对话框会按输入类型误改场景类型
- 推流 URL 与串流密钥可能重复拼接
- 混音器滚动区继承 Qt 默认浅色背景导致大面积发白

### 测试

- 新增 `mixvera_project_tests`（工程 JSON 往返、默认工程、图层几何）
- 新增 `mixvera_media_tests`（屏幕采集出帧、窗口枚举、合成非黑、ffmpeg 录制）
- 扩充 `mixvera_ui_smoke_tests`（默认工程、CUT/AUTO/T-BAR、监视器出帧、场景选择、界面录制落盘）

## [0.1.0] — 2026-11-24

- 服务化内核、Stub 媒体引擎、Qt 界面骨架
- PGM/PVW 模拟监视器、CUT/AUTO/T-Bar、音频推子、输出启停、Replay 骨架
