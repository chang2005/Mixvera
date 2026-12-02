# Mixvera 架构

`0.8.0` 沿用「服务化内核 + Qt 前端 + 可替换媒体引擎」：真实采集、色度键控、输入效果、场景合成、转场渲染、标题包装与 ffmpeg 输出都在 UI 层完成，服务层保持无 Qt 依赖、可单测。中文界面通过 Qt `QTranslator` 加载内嵌 `.qm`；0.5 的叠加层与标题、0.6 的竖屏画布、抠像、标题包装与命名预置、0.7 的新输入、PlayList、逐层叠加与输出窗口、0.8 的流 / NDI / DVD / 即时回放 / PowerPoint / 虚拟演播室 / 浏览器输入、MultiCorder、Web 控制器、Tally、脚本、触发器、警报与音频监听都不改变服务层接口。

## 目录

```text
apps/mixvera          应用入口（--screenshot / --settings-screenshot / --add-input-screenshot / --dump-ui / --project）
src/mixvera/core      领域模型、工程序列化、事件总线、服务容器、生命周期
src/mixvera/services  输入、切换、转场、音频、输出、回放、设备
src/mixvera/control   JSON-RPC 控制协议骨架（尚未绑定网络）
src/mixvera/engine    MediaEngine 抽象与 Stub 后端
src/mixvera/ui        Qt Widgets 界面（main_window / transition_bar / input_panel /
                      add_input_dialog / settings_dialog 等）
  ├─ media            采集提供者、NDI 运行库、即时回放缓冲、色度键控、标题包装 / 二维码、
  │                    合成器、ffmpeg 录制器 / 推流、音频电平与监听
  └─ platform         Win32 窗口枚举与窗口捕获
tests                 core / project / ui smoke / new services / media
third_party           nlohmann/json
```

## 分层规则

1. `core` 不依赖 Qt：领域类型、工程 JSON、服务与事件总线都能在纯 C++ 测试里跑。
2. `ui` 不直接改 `SwitcherService` 以外的业务状态；切换、转场、音频都走服务层。
3. `ui/media` 是这一版的渲染核心：采集 → 缓存 → 合成 → 转场 → 显示/输出，一条时间线。
4. `MediaEngine` 仍是后端抽象点；当前 Stub，未来的外部引擎适配层可替换 `ui/media` 的采集实现而不动界面。

## 一次显示 tick 的数据流

```text
MainWindow::tick()                      30 fps（可随工程 fps 变化）
  ├─ InputService::inputs()             取全部输入（含场景）
  ├─ Compositor::sync(inputs)           输入变化时重建 provider，并下发画布尺寸
  ├─ Compositor::refresh(inputs)        每个 SourceProvider 取最新一帧，进帧缓存
  │    ├─ 屏幕/窗口：grabWindow
  │    ├─ 摄像头：QCamera + QMediaCaptureSession → QVideoSink
  │    ├─ 视频：QMediaPlayer → QVideoSink（循环）
  │    ├─ 图片：QImage
  │    ├─ 标题：内置样式 QPainter 现画；包装样式由 TitlePackage::render 栅格化
  │    ├─ 纯色/测试图案：QPainter 现画
  │    ├─ 若输入开启抠像：applyChromaKey(帧) → 预乘 ARGB
  │    └─ 若输入有 fx* 参数：applyInputEffects(帧) → 裁剪/镜像/调色/变换/边框
  ├─ 若 AUTO 中：推进 position；到达 100% 时 take() 并归零
  ├─ renderInput(program) / renderInput(preview)
  │    └─ 若为 Scene：按 items 顺序合成，几何用 0..1 归一化坐标
  ├─ 若转场中：mix(program, preview, kind, position)
  ├─ 若 FTB：fadeToBlack
  ├─ applyOverlays(PGM)                 逐层全屏 / PIP / 变换 / 边框 / 自动隐藏
  ├─ StageView::setFrame(PGM / PVW)
  ├─ ProgramOutputWindow::setFrame(PGM) 第二屏（可选）
  ├─ MultiviewWindow::setTiles(...)     窗口可见时刷新
  └─ Recorder::submit(PGM)              → ffmpeg stdin（录制 / 推流）
```

缩略图每 6 个 tick 刷新一次（约 5 fps），只做缩放，不重新采集。

转场推进由同一个 tick 驱动：`AUTO` 用 `QElapsedTimer` 计算进度，`T-BAR` 由滑块值直接给进度；到达 100% 时调用 `SwitcherService::take()` 交换 PGM/PVW，并把进度归零。AUTO 的完成检查必须位于采样 / 渲染两条总线之前：否则结束帧仍按旧 PGM 渲染，下一 tick 才换成新节目，形成一帧闪回。`Quick Play` 走 `Compositor::restart(id)` → `SourceProvider::restart()`，只重置播放位置 / 时钟，不重建采集源。Input Select 的批量添加由 `AddInputDialog::count()` 驱动，`MainWindow::onAddInput()` 为每个副本分配唯一 id 与不重复名称。

## 领域模型

```c++
InputKind: Unknown | TestPattern | ScreenCapture | WindowCapture | Camera |
           Image | MediaFile | Photos | ImageSequence | VideoPlaylist |
           VideoDelay | Title | Color | Scene | DeckLink | Ndi

InputDescriptor {
  id, name, kind, active
  params  // monitor / window / device / file / folder / files / fps / interval /
          // delaySeconds / text / color / size / align / captions / tickerSpeed /
          // chroma*（键控参数）/ fx*（位置、裁剪、边框、调色）/ category /
          // package / titleText:* / titleColor:* / titleImage:* /
          // titlePreset:* / titlePresetActive / titlePresetChanged
  items   // Scene only：{inputId, x, y, width, height, opacity, visible}
  hasAudio, volumeDb, muted
}

Project {
  name, canvas { width, height, fps }   // 竖屏 / 横屏 / 方形由宽高决定
  inputs[]
  programId, previewId
  transition { kind, durationMs }
  overlays[4] { layer, inputId, enabled, mode, x, y, width, height, opacity,
                panX, panY, zoomX, zoomY, rotate, borderWidth, borderRadius,
                borderColor, durationMs }
  playlist { name, items[{inputId, durationMs, transition, transitionDurationMs}],
             loop, manual, clearOverlays }
  outputs { recordingDirectory, streamUrl, streamKey, recordingBitrateKbps,
            recordingFragmented, recordingContainer, externalScreen,
            externalAlwaysOnTop, externalHideCursor }
}
```

场景是 `kind == Scene` 的输入，因此「切换目标」统一是 input id：输入切换与场景切换在同一套状态机里成立，`SwitcherService` 的既有测试不需要改写。

## 采集与合成

- `SourceProvider` 只有一个职责：返回最新一帧。设备类（摄像头、播放器）由回调更新缓存帧，调用方永远不阻塞。
- `Compositor` 持有 `id → provider` 与 `id → 最新帧` 两张表；`sync()` 只在输入种类或参数变化时重建 provider。
- 合成用 `drawCover`（等比铺满、居中裁切），图层透明度取自 `SceneItem::opacity`。
- 转场在帧层面实现：Fade 叠透明度，Wipe 裁剪矩形，Slide 平移两帧，Zoom 交叉缩放。

## 画布、抠像与字幕

- **画布**：`Project::canvas` 是唯一尺寸来源。`MainWindow::setCanvasSize()` 钳制宽高、更新工程与「视图 → 竖屏画布」勾选状态、调用 `Compositor::setCanvasSize()`、刷新监视器并保存；设置对话框与 `--canvas` 只是入口。录制、推流与快照都消费合成器输出，因此输出尺寸自动跟随画布。
- **画布感知的 provider**：`SourceProvider::setCanvasSize(QSize)` 默认空实现；`TitleProvider` 用它计算 `unit = 画布宽 / 1280`，把字体、边距、卡片与滚动速度按比例缩放，竖屏下字幕仍落在画面内。
- **抠像**：`ui/media/chroma_key.{hpp,cpp}` 定义 `ChromaKeySettings`、`inputSupportsChromaKey()` 与 `applyChromaKey()`。`Compositor::refresh()` 对屏幕 / 窗口 / 摄像头 / 图片 / 视频帧应用键控，再写入帧缓存；输出为 `Format_ARGB32_Premultiplied`，后续 `QPainter` 直接合成。算法比较归一化 RGB 色度（不是原始 Cb/Cr），相似度决定阈值、平滑度决定羽化、溢色抑制压掉键色通道。
- **参数稳定性**：`Compositor::providerParams()` 会剔除所有 `chroma*` 键，因此调抠像参数不会触发摄像头或采集 provider 重建，画面不闪断。
- **字幕**：标题样式 `caption` / `ticker` 由 `TitleProvider` 绘制；`captions` 为多行预置文案，`captionIndex` 指向当前行，输入条右键逐句切换时同时写回 `captionIndex` 与 `text`，随工程持久化。
- **代价**：抠像在 UI 线程逐帧处理，1080p 下每帧约 200 万像素；与采集、合成共用一条时间线，低端机器上 4K 输入会掉帧，后续把采集、键控与合成移到工作线程。

## 输入效果、PlayList 与输出窗口（0.7）

- **输入效果**：`ui/media/input_effects.{hpp,cpp}` 定义 `InputEffectsSettings`、`inputEffectsSettings()`、`inputEffectParam()` 与 `applyInputEffects()`。顺序是裁剪 → 镜像 → 调色 / 锐化 → 平移 / 缩放 / 旋转 → 边框 → 预乘 ARGB；中性设置提前返回，不做整帧拷贝。`Compositor::providerParams()` 剔除 `fx*` 与 `category`，与 `chroma*` 一样不触发 provider 重建。
- **新输入**：`source_providers.cpp` 增加 `PhotosProvider`（QElapsedTimer 控制幻灯片）、`ImageSequenceProvider`（按 fps 取帧）、`VideoPlaylistProvider`（QMediaPlayer + 文件列表）、`VideoDelayProvider`（QMediaPlayer 循环解码 + `std::deque` 帧队列，上限 900 帧）。四者都实现 `SourceProvider`，不改变合成器接口。
- **PlayList**：`Playlist` 是工程模型，`PlaylistDialog` 只编辑；`MainWindow::tick()` 用 `QElapsedTimer` 在非手动模式下推进，`playlistActivate()` 设置每项转场与时长、可选清叠加，第一项硬切，后续走 `TransitionService`。播放结束恢复原转场。
- **逐层叠加**：`Compositor::applyOverlays()` 按层号 1→4 绘制；`OverlayMode::PictureInPicture` 用归一化矩形，变换围绕目标中心应用，边框在图像之后单独绘制。`OverlaySettingsDialog` 编辑 4 层并写回工程；`MainWindow` 用 `overlayClocks[4]` 实现自动隐藏。
- **输出窗口**：`ProgramOutputWindow` 是无边框全屏 `QWidget`，按屏幕等比信箱绘制节目帧，支持置顶与隐藏光标；`MultiviewWindow` 绘制 Program / Preview 与输入网格，仅在可见时由 tick 刷新。两者都不参与录制管线。
- **预设与快捷键**：`MainWindow::writeSession()` 始终写 AppData 会话文件，`savePreset()` 才写用户预设并清除脏标记；`maybeSavePreset()` 在新建 / 打开 / 关闭前询问。`ShortcutBinding` + `QAction` 注册表替代硬编码 `QShortcut`，绑定存 `QSettings`，设置对话框负责编辑与冲突检测。

## 输入后端、控制与设置（0.8）

- **Provider 分派**：`source_providers.cpp` 的工厂先检查 `isLiveProviderKind()`，把 Stream / DVD / PowerPoint / VirtualSet / Browser / Ndi / Replay 交给 `live_providers.cpp`；其余沿用 0.7 的 Qt Multimedia / 自绘 provider。所有 provider 仍只实现 `SourceProvider` 的 `frame()` / `update()` / `restart()` / `setCanvasSize()`。
- **流与 DVD**：`FfmpegVideoProvider` 在子进程 stdout 上累积 `rawvideo bgra` 帧，按 `WxH×4` 切帧；`scale/pad/fps` 保证任意源尺寸铺满画布。启动前可从 `QStandardPaths::findExecutable("ffmpeg")` 判断可用性，缺失时返回错误帧而不是崩溃。
- **NDI**：`ndi_runtime.{hpp,cpp}` 定义与 SDK 布局一致的最小结构体，`QLibrary::resolve` 绑定 `NDIlib_initialize` / `find_create_v2` / `recv_create_v3` / `recv_capture_v2`。`NdiReceiver` 只负责发现、连接、取帧与 UYVY 解码；`NdiProvider` 把它包装成 provider。库搜索与错误信息集中在 `ndiRuntimeInfo()`，设置 → 解码器复用同一入口显示状态。
- **即时回放**：`replay_buffer.{hpp,cpp}` 的环形缓冲以 JPEG 保存，`programReplayBuffer()` 由 `MainWindow` 在 tick 中 `push()`；`ReplayProvider` 的 `frame()` 按 `replaySpeed` 推进游标，到末尾时根据 `loop` 回到起点或停在最后一帧。缓冲只在主窗口启用即时回放输入或回放功能时写入。
- **PowerPoint / 虚拟演播室 / 浏览器**：三者都在 `live_providers.cpp`。PowerPoint 用 `QProcess` 调 PowerShell COM 导出 PNG，完成后轮询目录；VirtualSet 组合 `QCamera`、`applyChromaKey()` 与背景图，`Compositor` 通过 `InputKind::VirtualSet` 跳过二次抠像；Browser 用 `CreateToolhelp32Snapshot` / `EnumWindows` 找 Edge 应用窗口，再 `PrintWindow` 到 DIB。
- **MultiCorder**：`MultiCorderDialog` 只收集输入 id 与目录；`MainWindow` 为每个 id 创建 `Recorder`，在 tick 中调用 `renderInputFrame()` 后逐路 `submit()`。关闭对话框或主窗口时统一停止，避免残留 ffmpeg 进程。
- **Web / Tally / 脚本**：`WebController` 用 `QTcpServer` 解析最小 HTTP/1.1，`TallyService` 用 UDP / TCP / 串口发换行文本，`ScriptRunner` 用 `QJSEngine` 暴露白名单命令；三者的回调都由 `MainWindow` 注入，便于无界面测试。`AlertOverlay` 是纯 `QImage` 后处理，不依赖窗口。
- **设置应用**：`AppSettings` 的 `toJson()` / `fromJson()` 负责边界夹紧，`load()` / `save()` 用 `QSettings`；`MainWindow::applyAppSettings()` 是唯一应用点，负责重启监听 / 服务、设置 tick 间隔、缩略图节流与解码器参数。

## 标题包装与预置

- **包模型**：`ui/media/title_package.{hpp,cpp}` 的 `TitlePackage` 是只读文档模型，`load()` 支持 `.gtzip`（内置只读 ZIP 读取器读 `document.xml` / `resources.xml`，stored / deflated，拒绝加密与 Zip64）、未压缩目录与散装 `.xaml` 包装文档；`render(canvas, textOverrides, colourOverrides, imageOverrides, animationSeconds, tickerSeconds, countdowns, dataChangeSeconds)` 返回透明背景的 `QImage`。
- **解析**：`nodeFrom()` 递归文档树，把 `Type` / `Dimensions` / `Location` / `Transform` / `Brush` / `Storyboard` 变成 `Node` / `BrushData` / `AnimationData`；`storyboardFrom()` 只保留入口、`TransitionOut`、`DataChangeIn`、`DataChangeOut` 四类，`Continuous` / `Page1` 不参与。`Transform Rotate` 取 `x,y,z` 的 z 分量，绝对值 >6.5 视为角度，否则按弧度。
- **绘制**：`drawNode()` 对容器与叶子统一应用动画状态（透明度、位移、缩放、旋转、Reveal 裁切）；`drawTextNode()` 处理字体 / 对齐 / 换行，`drawImageNode()` 处理铺满 / 等比，`drawTickerNode()` 递归取模板里最宽的 TextBlock 并水平或竖向滚动，`drawQrNode()` 调用 `qr_encoder`。
- **编码**：`qr_encoder.{hpp,cpp}` 实现 ISO/IEC 18004 字节模式（ECC M、版本 1–10、RS GF(256)、交错、对齐图形、格式 / 版本 BCH、8 种掩码惩罚选择），返回模块矩阵；超过 213 字节返回空。
- **时钟**：`titlePackageClockText()` 用 `ClockParts` 解析 .NET 自定义格式，`{0:...}` 支持大小写 `H/h`、`m`、`s`、`f/F`、`t/tt`、`d/M/y`、引号 / 转义 / `%`，倒计时使用 `|` 后段。
- **在 provider 中**：`TitleProvider::applyParams()` 收集 `titleText:` / `titleColor:` / `titleImage:` 与 `titlePresetChanged`，按需 `TitlePackage::load()`；`packageFrame()` 用 `packageClock_` / `tickerClock_` 驱动动画，预置切换时用 `presetChangedMs_` 选择 `DataChangeIn`。`update()` 在样式与包装路径不变时原地生效，`Compositor::sync()` 借它保留动画时钟。
- **预置**：`MainWindow::onTitleAction()` 的 presetSave / presetNext / presetPrev / presetClear 把全部元素覆盖快照到 `titlePreset:<n>:...`；应用前擦除当前覆盖，写入预置后再写 `titlePresetActive` 与 `titlePresetChanged`。预置随工程 JSON 持久化。

## 输出

`Recorder` 用 `QProcess` 启动 ffmpeg，输入是 `rawvideo/bgra` 原始帧，编码 `libx264`（不存在时回退 `mpeg4`）；`WxH` 取自工程画布，竖屏时就是 `1080x1920`：

```text
ffmpeg -f rawvideo -pix_fmt bgra -s WxH -r FPS -i pipe:0 -an -c:v libx264
       -b:v BITRATE -maxrate BITRATE -bufsize 2×BITRATE -g FPS×2 ...
```

`RecordingOptions` 增加容器（MP4 / MKV）、码率与容错 MP4：MKV 用 `-f matroska`，容错 MP4 用 `-movflags +frag_keyframe+empty_moov+default_base_moof`，普通 MP4 用 `+faststart`。录制与推流各一个进程，同一帧同时写入。停止时关闭 stdin 并等待 ffmpeg 收尾，保证文件完整；`RecordingInfoDialog` 读取 `Recorder` 状态与文件大小，每 500 ms 刷新。音频仍为 `-an`。

## 音频

`AudioMeter` 打开系统默认录音设备（`QAudioSource`，48 kHz / 单声道 / Int16），每个 tick 计算 RMS 转 dBFS，带快起慢落。混音器只展示主输出电平；每路推子与静音写入 `AudioService` 与工程，尚未参与输出混音。

## 工程持久化

`core/project.cpp` 负责 JSON 往返。`MainWindow` 在切换、增删输入、改设置后写回 `%APPDATA%/Mixvera/project.json`，退出时再写一次；启动读回，失败则回落到 `makeDefaultProject()`。

## 线程模型

全部在 UI 线程：屏幕抓取、合成、ffmpeg 写入都由定时器驱动。摄像头与视频帧通过 Qt 的信号进入缓存，不额外起线程。4K 屏幕采集在低端机器上可能掉帧，下一版会把采集与合成拆到工作线程。

## 引擎抽象

引擎抽象只影响 `mixvera_engine` 与链接。若接入外部媒体引擎，计划由新的适配层提供 source/scene/transition 的真实实现，`ui/media` 的采集器退化为可选后端，界面与工程模型不变。