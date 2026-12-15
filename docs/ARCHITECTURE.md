# Mixvera 架构

**简体中文** ｜ [English](ARCHITECTURE.en.md)

`0.9.1` 沿用「服务化内核 + Qt 前端 + 可替换媒体引擎」：真实采集、色度键控、输入效果、场景合成、转场渲染、标题包装、混音与 ffmpeg 输出都在 UI 层完成，服务层保持无 Qt 依赖、可单测。中文界面通过 Qt `QTranslator` 加载内嵌 `.qm`；0.5 的叠加层与标题、0.6 的竖屏画布、抠像、标题包装与命名预置、0.7 的新输入、PlayList、逐层叠加与输出窗口、0.8 的流 / NDI / DVD / 即时回放 / PowerPoint / 虚拟演播室 / 浏览器输入、MultiCorder、Web 控制器、Tally、脚本、触发器与警报、0.9 的 48 kHz 混音总线与带音频录制、0.9.1 的六总线 DSP、Stinger、PTZ、标注、数据源、硬件编码与多路推流都不改变服务层接口。

## 目录

```text
apps/mixvera          应用入口（--screenshot / --settings-screenshot / --add-input-screenshot / --dump-ui / --project）
src/mixvera/core      领域模型、工程序列化、事件总线、服务容器、生命周期
src/mixvera/services  输入、切换、转场、音频、输出、回放、设备
src/mixvera/control   JSON-RPC 控制协议骨架（尚未绑定网络）
src/mixvera/engine    MediaEngine 抽象与 Stub 后端
src/mixvera/ui        Qt Widgets 界面（main_window / transition_bar / input_panel /
                      add_input_dialog / settings_dialog 等）
  ├─ media            采集提供者、NDI 运行库、即时回放缓冲、色度键控（含区域掩码）、
  │                    标题包装 / 二维码 / Effect 渲染、合成器、Stinger 播放器、标注、
  │                    VISCA 客户端、ffmpeg 录制器、编码器探测、多目标推流、混音总线、
  │                    音频 DSP、音频电平与设备采集
  └─ platform         Win32 窗口枚举与窗口捕获
tests                 core / project / ui smoke / new services / media（共 15 个目标）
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
  │    └─ Stinger：StingerPlayer 的 RGBA 帧按 position 叠在 mix 之上，
  │       position ≥ 切入点时调用 take()（与 AUTO 同一处、同一帧）
  ├─ 若 FTB：fadeToBlack
  ├─ applyOverlays(PGM)                 逐层全屏 / PIP / 变换 / 边框 / 自动隐藏
  ├─ Telestrator::compose(PGM)          标注画在叠加层之上，不进 MultiCorder
  ├─ StageView::setFrame(PGM / PVW)
  ├─ ProgramOutputWindow::setFrame(PGM) 第二屏（可选）
  ├─ MultiviewWindow::setTiles(...)     窗口可见时刷新
  ├─ StreamOutput::submit(PGM, …)       每个推流目标：缩放 → 有界队列 → 工作线程
  ├─ Recorder::submit(PGM)              → ffmpeg stdin（录制 / 多路录制）
  └─ AudioEngine::setChannels(...)      → 调音台电平（音频由 AudioEngine 自己的 20 ms 定时器混音）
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
  stinger { path, cutPointMs, audio, durationMs }        // 0.9.1
  audio { channels[{id, gainDb, muted, solo, pan, mixerMask, dsp}],
          buses[6]{gainDb, muted}, recordingBus }         // 0.9.1
  ptz { cameras[{name, address, port, panSpeed, tiltSpeed, zoomSpeed,
                 presets[6]{pan, tilt, zoom, focus}}] }   // 0.9.1
  dataSources[{name, kind(literal|file|http), source, intervalMs, enabled}]  // 0.9.1
  streamTargets[{enabled, name, url, key, scaleHeight, fps, bitrateKbps,
                 encoder, codec, enhancedRtmp, audioBus}]  // 0.9.1
  outputs { recordingDirectory, streamUrl, streamKey, recordingBitrateKbps,
            recordingFragmented, recordingContainer, audioBitrateKbps,
            externalScreen, externalAlwaysOnTop, externalHideCursor }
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
- **区域抠像（0.9.1）**：`ui/media/chroma_region.{hpp,cpp}` 把 `chromaRegionMode` / `chromaRegionRect` / `chromaRegionPoints` 解析成 `ChromaRegion`。矩形模式把逐像素循环收缩到 ROI；多边形模式在**参数变化时**用 `QPainterPath` 光栅化成 1-bit `Format_Mono` 掩码并缓存，逐帧只查表。三个键都以 `chroma` 开头，因此仍在 `providerParams()` 的剔除范围内。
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
- **流与 DVD**：`FfmpegVideoProvider` 在子进程 stdout 上累积 `rawvideo bgra` 帧，按 `WxH×4` 切帧；`scale/pad/fps` 保证任意源尺寸铺满画布。启动前用 `findFfmpeg()` 判断可用性，缺失时返回错误帧而不是崩溃。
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
- **Effect（0.9.1）**：`visualChildren()` 不再丢弃 `*.Effects`；`title_effects.{hpp,cpp}` 把序列化的 `"Shadow:3:#8C000000:5,5;Skew:25,0"` 解析成 `TitleEffect`，由 `applyTitleEffects()` 在**子节点绘制完成之后、合成进父节点之前**渲染。实现是手写可分离卷积（水平 + 垂直两趟）作用在 `Format_ARGB32_Premultiplied` 上：卷积前按 alpha 还原颜色、卷积后乘回，避免边缘发暗。开销由子节点包围盒加特效外扩量（`effectMargin()`）界定，半径 > 8 时按 `1/2^k` 降采样，静态标题按（参数, 布局）缓存。未知 `Type` 原样渲染子节点并只记一次日志。
- **编码**：`qr_encoder.{hpp,cpp}` 实现 ISO/IEC 18004 字节模式（ECC M、版本 1–10、RS GF(256)、交错、对齐图形、格式 / 版本 BCH、8 种掩码惩罚选择），返回模块矩阵；超过 213 字节返回空。
- **时钟**：`titlePackageClockText()` 用 `ClockParts` 解析 .NET 自定义格式，`{0:...}` 支持大小写 `H/h`、`m`、`s`、`f/F`、`t/tt`、`d/M/y`、引号 / 转义 / `%`，倒计时使用 `|` 后段。
- **在 provider 中**：`TitleProvider::applyParams()` 收集 `titleText:` / `titleColor:` / `titleImage:` 与 `titlePresetChanged`，按需 `TitlePackage::load()`；`packageFrame()` 用 `packageClock_` / `tickerClock_` 驱动动画，预置切换时用 `presetChangedMs_` 选择 `DataChangeIn`。`update()` 在样式与包装路径不变时原地生效，`Compositor::sync()` 借它保留动画时钟。
- **预置**：`MainWindow::onTitleAction()` 的 presetSave / presetNext / presetPrev / presetClear 把全部元素覆盖快照到 `titlePreset:<n>:...`；应用前擦除当前覆盖，写入预置后再写 `titlePresetActive` 与 `titlePresetChanged`。预置随工程 JSON 持久化。

## Stinger、PTZ、标注与数据源（0.9.1）

- **Stinger**：`core::TransitionKind::Stinger` 与 `core::StingerSlot`（片段路径、切入点毫秒、音频模式、时长）进领域模型；`TransitionService::release()` 增加 Stinger 分支，用槽位切入点而不是 0.5 阈值判定完成。`ui/media/stinger_transition.{hpp,cpp}` 的 `StingerPlayer` 是独立解码器：向 ffmpeg 要 `rgba` 而不是复用 `MediaFileProvider`（读成 `RGB32` 丢 alpha）或 `live_providers`（固定 `bgra`）。帧按 `-re` 节奏到达画布尺寸与帧率，所以播放跟着转场时钟走，不需要第二个定时器，也不缓存整段片段。`keyBlackToAlpha()` 把黑底按亮度转透明并带短斜坡，覆盖「导出的是普通 RGB 片段」这种常见情况。切节目仍在 `MainWindow::tick()` 内、`renderInput()` 之前，与 AUTO 完全同一处，不另起定时器。
- **PTZ**：`ui/media/visca_client.{hpp,cpp}` 只负责 VISCA over IP（UDP 52381）：8 字节报文头（payload type、长度、大端序号）+ 经典 VISCA 载荷，纯函数 `viscaPacket()` / `parseViscaPacket()` 可单测。`ViscaClient` 同时只有一条命令在飞，1 s 超时、3 次重试、按住的重复命令去重，摄像机断电不会把队列卡死。`services/ptz_service.{hpp,cpp}` 把 8 向平移 / 俯仰 / 变焦 / 对焦 / 回中 / 预置位映射成命令，预置位存进工程；`ui/ptz_dialog.{hpp,cpp}` 是 8 向盘 + 摇杆 + 6 个预置位，入口在工具菜单与输入条右键菜单。
- **标注**：`ui/media/telestrator.{hpp,cpp}` 只保存归一化节目坐标下的笔画（自由线 / 直线 / 箭头 / 矩形 / 椭圆 / 文字）与淡出计时，不持有控件、不起定时器。`StageView` 与 `ProgramOutputWindow` 把鼠标事件反算成画面坐标（`framePointFromWindow()` 拒绝黑边）后交给它，主窗口每 tick 调 `compose()` 画到节目帧上。这样节目监视器、全屏输出与快照共用同一份绘制代码。标注画在叠加层之上，但**不进入** `renderInputFrame()` 的干净路径，因此 MultiCorder 不受影响。
- **数据源**：`services/data_source_service.{hpp,cpp}` 用一个重复 tick 检查哪些来源到期，本地文件 / HTTP GET / 字面量都走同一条路径；间隔夹紧到 250 ms。取数失败保留上一次有效值并标记 `stale`，屏幕上冻结数字而不是换成错误文本。标题绑定用**现有的 `titleText:` 键**加 `{{name}}` 占位符，`ui/media/data_binding` 是进程级的单向表（主窗口写、provider 读），因为 title provider 会随输入变化重建，不能持有服务指针。未知占位符原样保留，让拼写错误可见。

## 输出

`Recorder` 用 `QProcess` 启动 ffmpeg，视频输入是 `rawvideo/bgra` 原始帧，编码 `libx264`（不存在时回退 `mpeg4`）；`WxH` 取自工程画布，竖屏时就是 `1080x1920`：

```text
ffmpeg -f rawvideo -pix_fmt bgra -s WxH -r FPS -i pipe:0
       -f s16le -ar 48000 -ac 2 -i tcp://127.0.0.1:PORT
       -c:v libx264 -b:v BITRATE -maxrate BITRATE -bufsize 2×BITRATE -g FPS×2
       -c:a aac -b:a 192k ...
```

`RecordingOptions` 带容器（MP4 / MKV）、码率、容错 MP4 与 `audioPort`：`audioPort == 0` 时退回 `-an`。MKV 用 `-f matroska`，容错 MP4 用 `-movflags +frag_keyframe+empty_moov+default_base_moof`，普通 MP4 用 `+faststart`。录制与推流各一个进程，同一帧同时写入。停止顺序是**先关音频通道、再关 stdin**：ffmpeg 只有在两个输入都结束时才会收尾，否则容器头写不完，文件大小为 0。

0.9.1 把这套参数构建拆成三层，录制与每个推流目标共用：

- **`EncoderProbe`**（`ui/media/encoder_probe.{hpp,cpp}`）在后台线程跑一次 `ffmpeg -hide_banner -encoders`，解析出编码器名表并缓存到进程结束；`candidates(codec)` 给出「硬件优先 → 软件 → mpeg4」的候选序列，`encoderArguments()` 按编码器族生成它真正认识的选项（NVENC / QSV / AMF / libx264 各不相同）。探测到不等于能初始化，所以启动流程是**探测 → 尝试 → 校验首包 → 降级重建**，全程异步，不在 UI 线程 `waitForFinished`。
- **`StreamOutput`**（`ui/media/stream_output.{hpp,cpp}`）是每个目标一对 `StreamWorker` + `FrameQueue`。worker 活在自己的 `QThread` 上，`enqueue()` 是排队调用；队列满时丢最旧帧并计数，用背压取代 0.8 的静默跳过。健康度（写入 fps、实际码率、丢帧、重连次数）由 UI 每 tick 轮询一次，断线按 1 / 2 / 4 / 8 / 15 s 指数退避重连。
- **协议 × 编码矩阵**：`streamProtocol()` 从 URL scheme 取协议，`protocolSupportsCodec()` 拒绝普通 RTMP 上的 HEVC（只在启用增强 RTMP 时尽力而为）。`formatArguments()` 决定封装：SRT / UDP / RTP / RIST → `mpegts`，RTSP → `rtsp` + TCP，其余 → `flv`。

## 音频

`ui/media/audio_engine.{hpp,cpp}` 是 0.9 的混音总线，进程级单例（`programAudioEngine()`），由 `MainWindow` 启停：

- **输入**：`submit(inputId, format, data)` 接受任意采样率 / 声道数 / 采样格式的 PCM，内部统一转成 48 kHz 立体声 float（Int16 / Int32 / Float / UInt8 都在 `sampleAt()` 里归一化，单声道复制到左右）。
- **重采样**：线性插值，`position` 以源帧为单位推进，步长为 `sourceRate / 48000`；消费掉的前缀立即从 `native` 中裁掉，避免无限增长。
- **每输入 DSP（0.9.1）**：`ui/media/audio_dsp.{hpp,cpp}` 的 `AudioDspChannel` 按固定顺序处理一块 960 帧的立体声：高通 / 低通（RBJ 双二阶，12 dB/倍频程）→ 四段峰值均衡 → 噪声门（向下扩展器，逐采样包络）→ 压缩器（6 dB 软拐点，逐采样包络）→ 等功率声像 → 推子斜坡。双二阶与包络状态按输入 id 常驻，只在采样率或声道数变化时 `reset()`，因此可变帧数不会打断滤波器；`configure()` 每块调用一次，参数变化按 20 ms 粒度生效，推子用上一块增益到目标增益的线性斜坡，不产生台阶。
- **求和与六总线**：每个 20 ms tick 取所有通道可用的最小帧数，逐通道跑 DSP，再按 `mixerMask` 累加到对应总线：bit0 = PGM，bit1–5 = AUX 1–5。每条总线乘自己的推子增益后过 `AudioLimiter`（−0.5 dBFS 零延迟反馈式峰值限幅），写 Int16。任一通道 solo 时只保留 solo 通道。
- **多路消费**：`QAudioSink` 供监听（`setMonitorDevice()`），以及 `openBusFeed(bus)` 给每条总线各开一个回环 `QTcpServer`，录制与每个推流目标按设置选总线。之所以走 TCP 而不是命名管道：ffmpeg 的 stdin 已经被 rawvideo 占用，而 Windows 命名管道需要 ffmpeg 侧能打开 `\\.\pipe\...`（实测不行），回环 TCP 两端都稳定。每 tick `write()` 后立即 `flush()`，消费者是独立进程，不能依赖事件循环。
- **电平**：`meterLevel()` 做 150 ms 峰值保持 + 每 tick 6 dB 回落，主表与每通道表共用同一套弹道；`MixerPanel::LevelMeter` 再叠一层视觉平滑。通道表另有推子前 / 推子后峰值与 RMS、压缩器增益衰减，总线各有自己的峰值表。
- **来源接入**：`MediaAudioTap` 把 `QAudioBufferOutput` 挂到 `QMediaPlayer` 上（媒体文件 / 视频列表 / 视频延迟），player 自己的 `QAudioOutput` 音量为 0，避免重复出声；`DeviceAudioCapture` 用 `QAudioSource` 采集设备（摄像头输入与音频输入）。
- **边界**：不做前瞻限幅、真峰值与响度；A–F 之外没有更多总线，总线本身也没有独立均衡 / 压缩。`AudioService` 保存增益 / 静音 / 独奏 / 路由位与 DSP 参数，实际混音在 UI 层的引擎里。

## 工程持久化

`core/project.cpp` 负责 JSON 往返。`MainWindow` 在切换、增删输入、改设置后写回 `%APPDATA%/Mixvera/project.json`，退出时再写一次；启动读回，失败则回落到 `makeDefaultProject()`。

## 线程模型

采集、合成、混音、录制写入都在 UI 线程，由定时器驱动；摄像头与视频帧通过 Qt 的信号进入缓存。混音总线是独立的 20 ms 定时器，与显示 tick 解耦，因此掉帧不会让音轨出现空隙。

0.9.1 引入两类工作线程，都只做「等外部进程」的事，不碰界面状态：

- **推流写入**：每个 `StreamOutput` 一个 `StreamWorker` + 有界 `FrameQueue`。UI 线程只做缩放与入队，队列满时丢最旧帧并计数；worker 在 `QThread` 上 `write()` 到 ffmpeg 的 stdin，慢 socket 不会拖慢 tick。
- **编码器探测**：`EncoderProbe` 把 `ffmpeg -encoders` 放到线程里跑，结果通过信号回到 UI，启动路径上不再有 `waitForFinished`。

PTZ 的 `ViscaClient` 是异步 `QUdpSocket` + 队列，但仍在 UI 线程：报文只有几十字节，命令按回包节流到每秒几十条，实测不拖 tick。4K 屏幕采集在低端机器上仍可能掉帧，后续会把采集与合成也拆到工作线程。

## 引擎抽象

引擎抽象只影响 `mixvera_engine` 与链接。若接入外部媒体引擎，计划由新的适配层提供 source/scene/transition 的真实实现，`ui/media` 的采集器退化为可选后端，界面与工程模型不变。

## 便携包与外部依赖

发布包只保证「解压即用」的几件事，其余都不依赖目标机器：

- **运行时**：`Mixvera.exe` 以 `-static-libgcc -static-libstdc++` 链接，导入表只剩系统 DLL 与 `Qt6*.dll`；`windeployqt --compiler-runtime` 仍会补上 `libwinpthread-1.dll`（Qt 自身需要），但不作为应用的可选依赖。
- **Qt 插件**：包内 `qt.conf` 声明 `Prefix = .` / `Plugins = .`，`main()` 在构造 `QApplication` 之前用 `GetModuleFileNameW` 求程序目录（此时 `applicationDirPath()` 还不可用），若存在 `platforms\qwindows.dll` 就把 `QT_PLUGIN_PATH` 覆盖为程序目录；找不到插件时交互模式弹窗、`--screenshot` 等自动化模式写 stderr 并返回 1。
- **ffmpeg**：`findFfmpeg()` 是唯一入口，顺序为 `MIXVERA_FFMPEG` → `ffmpeg.exe` → `ffmpeg\bin\ffmpeg.exe` → `bin\ffmpeg.exe` → `PATH`，结果缓存一次。录制、推流、DVD、MultiCorder 与流输入共用它。
- **打包校验**：`scripts/package.ps1` 在写出 zip 前用只含系统目录的 `PATH`、清空 `QT_PLUGIN_PATH` / `QT_QPA_PLATFORM_PLUGIN_PATH` 的环境启动暂存 exe 截一张图，60 秒超时即失败，因此「本机能跑、别机不能跑」不会再漏到发布里。
