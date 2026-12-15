# Mixvera 0.9.1 路线图

**简体中文** ｜ [English](ROADMAP.en.md)

> **状态：0.9.1 已完成** —— 四个里程碑（M1 标题 Effect 与区域抠像、M2 音频 DSP 与多总线、M3 硬件编码与多路推流、M4 Stinger / PTZ / 标注 / 数据源）全部落地，15 个测试目标通过，版本号已改为 `0.9.1`。下面的验收标准保留为回归检查清单。

0.9 已经把导播工作区、21 类输入、七种转场（`TransitionKind` 的七个枚举值，界面按变体排成九个按钮）、四路叠加层、抠像、标题包装、MultiCorder、带音频推流和控制面全部打通，并且做到了**单一 48 kHz 立体声节目总线**。0.9.1 在这条总线上继续往专业导播台的方向补四块能力：

1. **音频 DSP 与多总线** —— 从"采样级求和"升级为带处理链的 A–F 总线。
2. **Stinger / PTZ / 标注 / 数据源** —— 补齐现场制作里最常被问到的四类交互。
3. **硬件编码与多路推流** —— 一路编码变成 N 路独立目标，能选硬件编码器，能看健康度。
4. **标题 Effect 与区域抠像** —— 标题包装真正渲染 `Effect` 子树，抠像支持矩形 / 多边形区域。

原则不变，且在这一版里比任何时候都重要：**界面只显示真实存在的数据**。下面每一项的"验收标准"都写成可以跑、可以量、可以复现的形式；做不到的部分写进「0.9.1 明确不做」，不写在界面上。

## 里程碑总览

四个领域按**共享文件冲突从小到大**排序，一个里程碑一个提交，串行推进：

| 里程碑 | 领域 | 新增文件 | 主要改动面 | 预计规模 |
| --- | --- | --- | --- | --- |
| M1 | 标题 Effect 与区域抠像 | 5 | `media/title_package`、`media/chroma_key`、输入对话框 | 中 |
| M2 | 音频 DSP 与多总线 | 4 | `media/audio_engine`、`domain_types`、调音台、设置、录制 | 大 |
| M3 | 硬件编码与多路推流 | 5 | `media/recorder` 拆分、设置、工程 | 大 |
| M4 | Stinger / PTZ / 标注 / 数据源 | 10 | `transition_service`、`compositor`、`stage_view`、`main_window`、`input_panel` | 大 |

顺序不是按重要性排的，是按**谁最不碰别人**排的。M1 只碰媒体层和一个对话框；M4 要碰转场、合成、舞台视图、主窗口、输入面板和设置，放最后，这样前三轮的共享文件改动都已经落定，M4 不用跟任何人抢。

### 为什么是这个顺序

- M1 先把"看得见的画质问题"（标题模糊 / 发光缺失、抠像只能整幅）修掉，后面的截图与演示文档都受益。
- M2 在 M3 之前：多路推流每一路都要绑一条音频总线，M2 先把总线做出来，M3 直接消费，不用回头改。
- M3 在 M4 之前：推流目标的健康度和重连机制是独立的，先做完，M4 加标注时不用同时担心编码线程。
- M4 最后：它是唯一同时改 `domain_types.hpp` 的转场枚举、`compositor` 和 `stage_view` 的领域，冲突面最大。

## 共享文件冲突矩阵

`main_window.cpp`、`settings_dialog.cpp`、`project.{hpp,cpp}`、`CMakeLists.txt`、`tests/CMakeLists.txt` 被**四个领域全部**触碰。规则：

- 这四个文件只在**当轮里程碑的提交里**改，不在别的轮次里顺手改。
- `app_settings.{hpp,cpp}`、`domain_types.hpp` 被三轮触碰（M2/M3/M4 与 M1/M2/M4），新字段一律**追加**，不改既有字段语义。
- `translations/mixvera_zh_CN.ts` 每轮都会改，按里程碑提交，不做批量。
- `tests/ui/test_new_services.cpp` 里的设置页数量与标签列表是硬断言（当前 `QCOMPARE(nav->count(), 16)`）。**任何一轮新增设置页，必须在同一个提交里更新它。**

设置页的最终顺序在 M1 就定死，之后每轮只是把自己的页插到最终位置上，断言列表始终是"最终列表去掉还没做的项"，不重排：

| # | 页面 | 加入轮次 |
| --- | --- | --- |
| 1–5 | 显示 / 输出 I SRT / 选项 / 性能 / 解码器 | 0.9 已有 |
| 6 | PTZ | M4 |
| 7 | 数据源 | M4 |
| 8–10 | 录制 / 外部输出 / 音频 | 0.9 已有 |
| 11 | 音频 DSP | M2 |
| 12 | 音频输出 | 0.9 已有 |
| 13 | 推流目标 | M3 |
| 14–20 | Web 控制器 / Tally / 快捷键 / 触发器 / 脚本 / 警报 / 关于 | 0.9 已有 |

最终 20 页。M2 提交后断言为 17，M3 之后 18，M4 之后 20。

---

## ✅ M1 · 标题 Effect 与区域抠像

### 目标

标题包装里的 `Effect` 子树从"丢弃"变成"渲染"；抠像从整幅色度键控变成可选区域。

### 现状（已核对）

- `media/title_package.cpp` 的 `visualChildren()`（约 710–724 行）明确丢弃 `*.Fill`、`*.Stroke`、`*.Effects`、`*.Mask`、`Layer.Composition`、`Storyboard.Animations`。这就是 `Effect` 的挂载点。
- 渲染路径是 `QPainter` → `QImage(Format_ARGB32_Premultiplied)`（约 1749–1757 行），**`QGraphicsEffect` 在这条路径上不生效**，必须自己写卷积。
- 语料里实际出现的 `Effect` 只有 `Shadow` 和 `Skew`；`BlurAmount ∈ {3, 5, 9}`；`Angle` 是 `"-30,0"` 这样的逗号对。**没有 `Glow`**，但导播台用户预期有，所以自己实现一个。
- `media/chroma_key.cpp` 的 `applyChromaKey()`（104 行起）逐像素比较归一化 RGB 色度，`threshold = 0.03 + similarity*0.0055`，`feather = 0.004 + smoothness*0.0022`。
- `media/compositor.cpp` 的 `providerParams()`（21 行起）过滤掉 `chroma` 前缀和 `inputEffectParam()` 前缀的参数，注释写明是为了"调参不重建采集设备"。**新增的区域参数必须留在 `chroma` 前缀里。**

### 决策

**Effect 子集**：`Blur`、`Shadow`、`Glow`、`Skew`。未知 `Effect` 类型原样渲染子节点并只记一次日志，不报错、不空白。

**实现方式**：手写可分离卷积（水平 + 垂直两趟），输入输出都是 `Format_ARGB32_Premultiplied`。预乘 alpha 的坑要正面处理：卷积前把颜色除以 alpha、卷积后乘回，否则边缘会发暗。

**性能**：三层保护，按顺序生效。
1. 包围盒限制——只处理子节点实际占用的矩形加阴影 / 发光外扩量，不做全画面。
2. 半径降采样——`radius > 8` 时先按 `1/2^k` 缩小、卷积、再放大，误差落在视觉可接受范围。
3. 静态结果缓存——键为（Effect 参数, 子节点布局哈希, 帧序号仅在子节点动画时才变）。静态标题在整段播出里只算一次。

**组级 Effect 语义**：先展平组的子节点，在**现有的 opacity / rotate / scale / reveal 裁剪之内**施加 Effect，再合成进父节点。这样既保留现有动画，又让 Effect 跟随组的变换。

**区域抠像**：三个新参数，全部以 `chroma` 开头。
- `chromaRegionMode` = `full` / `rect` / `polygon`
- `chromaRegionRect` = 归一化 `x,y,w,h`
- `chromaRegionPoints` = 归一化点列

矩形模式直接把逐像素循环收缩到 ROI；多边形模式在**参数变化时**用 `QPainterPath` 光栅化成 1-bit `Format_Mono` 掩码，逐帧只查表，不逐帧重绘路径。

### 文件

新增：`src/mixvera/ui/media/title_effects.{hpp,cpp}`、`src/mixvera/ui/media/chroma_region.{hpp,cpp}`、`src/mixvera/ui/title_effect_dialog.{hpp,cpp}`、`tests/media/test_title_effects.cpp`、`tests/media/test_chroma_region.cpp`。

改动：`title_package.{hpp,cpp}`、`chroma_key.{hpp,cpp}`、`add_input_dialog.cpp`（抠像页加区域编辑控件；`detailsTabs_` 目前正好两页，追加是纯增量）、`CMakeLists.txt`、`tests/CMakeLists.txt`、翻译、文档。

### 验收标准

- 语料里含 `Blur` / `Shadow` / `Skew` 的标题包，渲染结果与参考 PNG 的逐像素平均误差 < 5%（参考图随测试数据入库）。
- `Glow` 在 1080p、全画面半径下，单帧耗时 < 4 ms（Release，`mixvera_media_tests` 里的基准用例）。
- 64×64 合成图 + 矩形 / 多边形区域：区域外像素**逐字节不变**（单元测试直接比 `QImage::bits()`）。
- 拖动抠像区域参数时，采集设备不重建（扩展已有的 provider 参数测试）。
- 静态标题连续 300 帧，Effect 只计算一次（计数器断言）。

### 风险与退路

- 预乘 alpha 的边缘发暗：退路是整条 Effect 链改为非预乘 `ARGB32` 中间缓冲，代价是内存翻倍。
- 发光溢出包围盒导致裁切：退路是把包围盒外扩量从固定 3×半径改成按实际 alpha 分布计算。
- 性能不达标：退路是 Effect 结果进 LRU 缓存（按参数 + 布局），并在 UI 上标注"该标题使用了较重特效"。

---

## ✅ M2 · 音频 DSP 与多总线

### 目标

一条立体声总线变成 A–F 六条总线，每条都能被录制或推流单独取用；每个输入有 EQ / 噪声门 / 压缩 / 声像处理链。

### 现状（已核对）

- `media/audio_engine.cpp` 的 `mix()` 是唯一逐采样插入点：取各通道 `ready.size()/2` 的最小值、上限 `kTickFrames * 4`，建 `std::vector<float> bus(frames*2, 0)`，逐通道乘 `dbToLinear(gain)` 累加。**这就是 DSP 与多总线的挂载点。**
- `openProgramFeed()` 用 `QTcpServer` + `QHostAddress::LocalHost, 0` 起一个回环端口，`closeProgramFeed()` 冲刷并断开——**这是多总线可以直接复制的模式**，改成 `openBusFeed(busId)` 即可。
- `core::AudioChannelState` 里的 `pan` 和 `mixerMask` 是**已存在但未被消费的接缝**。`mixerMask` 正好 6 位。
- 20 ms 一个 `QTimer` tick（`kTickMs = 20`，`kTickFrames = 960`），全程 UI 线程。
- `resample()`（212 行附近）与可变帧数会打断滤波器状态连续性。

### 决策

**总线定义**：`mixerMask` 的 6 位定为 A–F。bit0 = 主总线（Master），bit1–5 = AUX 1–5。语义：
- 主总线 = 所有路由到 bit0 的输入之和 → 主推子 → 限幅器。
- AUX 1–5 = 路由到对应位的输入之和，**推子后、主推子前**，每条 AUX 有独立发送电平。
- 每条总线各自一个 `QTcpServer` 回环，ffmpeg 侧用多个 `-i tcp://127.0.0.1:PORT` 同时取。录制在设置里选总线，默认主总线。

**每输入处理链**（固定顺序）：高通 / 低通 → 4 段参数均衡（双二阶，直接 II 型转置）→ 噪声门 → 压缩 → 等功率声像（消费现有的 `pan`）→ 总线发送。

**主总线处理链**：增益 → 峰值限幅。

**线程与粒度**：仍然在 UI 线程，但改成**整块处理**——一次处理 960 帧，而不是逐采样回调。这样 20 ms 是**处理粒度**，不是**参数粒度**。所有参数变化在块内用一阶平滑在 `kSmoothingMs = 20` 内过渡，消除 zipper 噪声。压缩器的 1–10 ms 起控 / 释放用逐采样包络，但**参数变化按块平滑**。0.9.1 **不做前瞻限幅**（前瞻会引入延迟、破坏 A/V 同步）；限幅器是零延迟反馈式峰值限幅，这一点写进设置页的说明文字。

**状态连续性**：双二阶状态与包络状态按输入 id 常驻在 DSP 对象里，只在采样率或声道数变化时 `resetState()`。可变帧数不再清空状态。

**计量**：每通道提供推子前 / 推子后峰值与 RMS，每条总线一个峰值表。现有的 `MixerPanel::setChannelLevels()` 扩展而不是替换。

### 文件

新增：`src/mixvera/ui/media/audio_dsp.{hpp,cpp}`、`src/mixvera/ui/audio_dsp_panel.{hpp,cpp}`、`tests/media/test_audio_dsp.cpp`、`tests/media/test_audio_bus.cpp`。

改动：`audio_engine.{hpp,cpp}`、`core/domain_types.hpp`（总线状态 + `mixerMask` 位定义注释）、`mixer_panel.{hpp,cpp}`（每通道 DSP 区 + 总线路由按钮）、`settings_dialog.cpp`（+ 音频 DSP 页，最终第 11 位）、`app_settings.{hpp,cpp}`（`audio/dsp/*`、`audio/bus/*`）、`project.{hpp,cpp}`（DSP 参数持久化，**保持 `version: 1` 可读**，新字段缺省即可）、`recorder.cpp`（总线选择）、`main_window.cpp`（馈送接线）、`tests/ui/test_new_services.cpp`（17 页）。

### 验收标准

- 双二阶幅频响应与双线性变换目标值在 1 kHz / 8 kHz 处误差 < 0.5 dB。
- 噪声门在 5 ms 内打开；压缩器在 −40…0 dBFS 范围内压缩比误差 < 0.5 dB。
- 1.5× 阶跃输入下，限幅器输出永不超过 0.0 dBFS（逐采样断言）。
- 路由测试：只路由到 AUX 2 的输入，出现在 AUX 2 的馈送里，其他总线全零。
- 录制选 AUX 2 时，录音内容与 AUX 2 馈送一致。
- 连续 10 分钟运行，六条总线同时取流，UI tick 抖动 p99 相比 0.9 基线增长 < 20%。

### 风险与退路

- 六条总线同时 `publish()` 写 socket 在 UI 线程上可能拖慢 tick：退路是把每条总线的 socket 写入移到独立工作线程（带丢弃策略），M2 先留好接口。
- 参数平滑与工程加载冲突（加载后第一块参数跳变）：退路是加载时直接把平滑目标置为当前值，不做斜坡。
- 计量开销：退路是 RMS 用 64 帧子块近似，峰值保持现有逻辑。

---

## ✅ M3 · 硬件编码与多路推流

### 目标

从"一路编码、写死参数、无健康度"变成"N 路独立目标、可选硬件编码器、可见健康度、可自动重连"。

### 现状（已核对）

- `media/recorder.cpp` 的 `encoderArgument()` 在**启动路径上同步**跑 `-encoders` 并 `waitForFinished(4000)`，只检查 `libx264`，失败就退 `mpeg4`。
- `startStreaming()`（202–259 行）**忽略** `options.bitrateKbps`，写死 `-c:v libx264 -tune zerolatency -b:v 4500k -maxrate 4500k -bufsize 9000k`。
- 没有连任何 `QProcess` 信号，没有码率、丢帧、断线计数。
- `AudioEngine::publish()` 每个 tick 给每个馈送 socket 写并 flush，`bytesToWrite() > kMaxSocketBacklog` 时**静默跳过**——多目标时这是潜在的逐目标 A/V 漂移源。

### 决策

**编码器探测**：新增 `EncoderProbe`，进程内只跑一次 `ffmpeg -hide_banner -encoders`，缓存结果集。候选顺序：`h264_nvenc`、`hevc_nvenc`、`h264_qsv`、`hevc_qsv`、`h264_amf`、`hevc_amf`，然后 `libx264`，最后 `mpeg4`。

**"探测到" ≠ "能初始化"**：驱动缺失、显卡不支持、显存不足都只在实际启动时才失败。所以启动流程是 **探测 → 尝试 → 校验首包写出 → 失败则降级 → 重建进程**，全程异步，不在 UI 线程 `waitForFinished`。降级事件要在 UI 上明说（"NVENC 不可用，已降级为 libx264"），不静默。

**每目标一个 `StreamOutput`**：各自持有 `QProcess`、各自的缩放帧缓冲、各自的音频总线 id。视频帧按（分辨率, 像素格式）分组，**同组只转换一次**，组内共享。

**写入离开 UI 线程**：每个 `StreamOutput` 一个工作线程 + 有界帧队列（丢最旧，丢弃计数上报）。用背压取代现在的静默跳过。

**健康度**：连 `QProcess::errorOccurred` / `finished` / `stateChanged`。每目标指标：写入 fps、实际码率、丢帧数、重连次数。目标启用期间断线自动重连，指数退避 1 / 2 / 4 / 8 / 15 s 封顶。

**码率**：每目标 `bitrateKbps` 生效，写死的 4500k 删除。界面给低 / 中 / 高 / 自定义四档。

**协议 × 编码矩阵**在对话框里强制：RTMP / SRT / UDP / RTP + H.264 允许；RTSP + H.264 允许；HEVC 允许在 SRT / UDP / RTP，以及**选了增强 RTMP 时**的 RTMP（标注为尽力而为）。

### 文件

新增：`src/mixvera/ui/media/encoder_probe.{hpp,cpp}`、`src/mixvera/ui/media/stream_output.{hpp,cpp}`、`src/mixvera/ui/stream_targets_dialog.{hpp,cpp}`、`tests/media/test_encoder_probe.cpp`、`tests/media/test_stream_targets.cpp`。

改动：`recorder.{hpp,cpp}`（抽出参数构建，改为多目标）、`settings_dialog.cpp`（+ 推流目标页，最终第 13 位）、`app_settings.{hpp,cpp}`（`stream/targets/*`）、`project.{hpp,cpp}`、`main_window.cpp`、`tests/ui/test_new_services.cpp`（18 页）。

### 验收标准

- 两个目标（1080p30 RTMP + 720p30 SRT）连续 10 分钟：丢帧 < 0.1%，两目标的 A/V 漂移 < 100 ms。
- UI tick 抖动 p99 相比单目标基线增长 < 10%。
- 强制指定一个不存在的编码器：自动降级为 libx264，并在 UI 上出现一条明确提示。
- 拔网线：目标进入重连、UI 不卡、恢复后自动续推；重连计数可见。
- 码率设置从 1500k 改到 8000k，实际码率跟随（用 ffprobe 在接收端核对）。

### 风险与退路

- 工作线程引入后与现有 `renderInput` 的帧所有权冲突：退路是每线程深拷贝一帧（成本可接受，1080p BGRA 约 8 MB/帧）。
- 硬件编码器质量差（NVENC 默认预设偏低）：退路是给每个编码器一套调参映射，不暴露原始 ffmpeg 参数。
- 增强 RTMP 的兼容性不确定：退路是矩阵里直接把 HEVC + RTMP 标为不支持，UI 上灰掉。

---

## ✅ M4 · Stinger / PTZ / 标注 / 数据源

### 目标

补齐现场制作里最常被问的四类交互，并且**不引入任何厂商 SDK**。

### 现状（已核对）

- `TransitionKind` 只有 Cut / Fade / Wipe / Slide / Zoom / Fly / Cube，没有 Stinger。
- `TransitionState` 只有一个线性 `position`；`TransitionService::release()`（42 行的文件）用 `position >= 0.5F` 判定完成——**Stinger 的切入点不能跟这个阈值打架**。
- `MainWindow::tick()`（1684 行起）顺序是：`compositor->refresh(all)` → 播放列表推进 → 叠加层自动隐藏 → **AUTO 推进 / take（注释写明要在采样总线之前）** → `renderInput(all, programInputId)`。Stinger 的切入点必须落在这一帧里。
- 两条解码路径都丢 alpha：`source_providers.cpp:1060`（MediaFileProvider）、`live_providers.cpp:263`（固定 `-pix_fmt bgra`）在 `:189` 读成 `Format_RGB32`。
- `StageView` / `ProgramOutputWindow` 是**纯绘制**的（`stage_view.cpp:83–91`），没有鼠标事件，也没有把窗口坐标映射回画面坐标的逻辑。
- 标题绑定目前是 `titleText:` / `titleColor:` / `titleImage:` 键，**没有 `DataFlags` 机制**。
- `input_panel.cpp` 的右键菜单（536 行起）已经有子菜单写法（Chroma Key、Title Controls），PTZ / 标注 / 数据源动作可以照抄。

### 决策

**Stinger 时序**：新增 `TransitionKind::Stinger` 与 `StingerSlot`（片段路径、切入点毫秒、音频模式）。时序仍然走现有的单一 `position`：`position = elapsed / totalMs`，当 `position >= cutPoint` 时切。`TransitionService::release()` 增加 Stinger 分支，用槽位的切入点而不是 0.5。切入动作在 `tick()` 内、`renderInput()` 之前调用 `switcher_->take()`——复用 AUTO 已经验证过的顺序，**不另起定时器**。

**Alpha 视频**：给 Stinger 自己的取帧器加一条独立的 `-pix_fmt rgba` 分支，不复用 `MediaFileProvider`（丢 alpha）也不复用 `live_providers`（固定 bgra）。退路：若当前打包的 ffmpeg 取不到 alpha，则对黑底做亮度键控并只提示一次。

**PTZ**：0.9.1 只做 **VISCA over IP**（UDP 52381）。不做 ONVIF，不做厂商 SDK，不做串口 VISCA。`ViscaClient` 是异步 `QUdpSocket` + 命令队列：同时只有一条在飞，1 s 超时，3 次重试，处理序号回显。`PtzService` 把 8 向平移 / 变焦 / 对焦 / 预置位映射成 VISCA 命令，预置位存进工程。界面是 8 向盘 + 变焦摇杆 + 6 个预置位，外加 `input_panel.cpp` 右键菜单入口，可通过现有快捷键系统绑定。

**标注**：`Telestrator` 保存一串归一化节目坐标下的笔画（自由线、直线、箭头、矩形、椭圆、文字），带淡出计时。输入来自 `StageView` / `ProgramOutputWindow`——两者要加鼠标按下 / 移动 / 抬起，以及一个把窗口坐标反算成画面坐标（抵消黑边）的映射。标注画在叠加层**之上**（它是对最终画面的批注），但**不进入** MultiCorder 的干净 `renderInput` 路径；"每目标是否包含标注"留给后续版本，写进「明确不做」。

**数据源**：`DataSourceService` 定时轮询本地文件 / HTTP GET / 手动字面量，产出命名值；标题通过**现有的 `titleText:` 键**用 `{{name}}` 占位符绑定，不引入 `DataFlags` 机制。间隔下限 250 ms，出错时保留上一次有效值并显示"已过期"标记。

### 文件

新增：`media/stinger_transition.{hpp,cpp}`、`media/telestrator.{hpp,cpp}`、`media/visca_client.{hpp,cpp}`、`services/ptz_service.{hpp,cpp}`、`services/data_source_service.{hpp,cpp}`、`ui/ptz_dialog.{hpp,cpp}`、`ui/data_source_dialog.{hpp,cpp}`、`ui/telestrator_toolbar.{hpp,cpp}`，以及 4 个测试文件。

改动：`domain_types.hpp`（`TransitionKind::Stinger` + `StingerSlot`）、`transition_service.cpp`（切入点分支）、`compositor.cpp`、`stage_view.cpp`、`main_window.cpp`、`input_panel.cpp`、`add_input_dialog.cpp`、`settings_dialog.cpp`（+ PTZ、+ 数据源，最终第 6、7 位）、`app_settings.*`、`project.*`、`tests/ui/test_new_services.cpp`（20 页）。

### 验收标准

- Stinger 切入点在 25 / 30 / 50 / 60 fps 下都落在切入点后一帧以内（帧号断言）。
- 1080p30 alpha Stinger 播放无撕裂（连续 600 帧逐帧检查 alpha 通道非二值化）。
- PTZ 摇杆连发 ≤ 30 命令/秒时 UI 不卡（tick 抖动 p99 不劣化），摄像机断电重上电后自动恢复。
- 标注笔画在节目 / 预览互换后仍留在原位；执行转场后清空。
- 绑定 `{{temp}}` 的标题在一个轮询周期内更新；接口返回 404 时保留上一次值并显示过期标记。

### 风险与退路

- 切入点与 `release()` 的 0.5 阈值冲突导致提前 take：退路是把完成判定改成"切入点后由 Stinger 自己发完成信号"，`release()` 只负责释放。
- 鼠标事件与舞台视图现有的点击选中逻辑冲突：退路是标注工具启用时独占鼠标，工具条关闭后恢复原行为。
- VISCA 各家实现有差异（序号回显、字节序）：退路是给每台设备一个"兼容模式"开关，失败时回落到无序号命令。

---

## 每轮的提交与验收门禁

每个里程碑一个提交，提交前全部满足：

1. 15 个测试目标全绿（`mixvera_core_tests`、`mixvera_project_tests`、`mixvera_ui_smoke_tests`、`mixvera_new_services_tests`、`mixvera_media_tests`，以及 0.9.1 新增的十个领域测试）。
2. `scripts/package.ps1` 仍能产出便携包，且**剥掉 PATH 的冒烟测试通过**（这是 0.9 修的 dll 问题，不能回退）。
3. 每个新增界面字符串都有 `tr()` 并有 zh_CN 译文。
4. 文档同提交更新，中英双语成对：`CHANGELOG.md` + `.en.md`（新增条目的同时修掉已过时的「已知边界」）、`docs/DESIGN.md` + `.en.md` 的边界段、`docs/UI-SPEC.md` + `.en.md`（若某条"有意不做的事"被推翻）。
5. 引入工作线程的轮次（M2 可能的退路、M3 必做）同时更新 `docs/ARCHITECTURE.md` + `.en.md` 的线程模型段。

## 0.9.1 明确不做

写在这里，就不写进界面：

- ONVIF、厂商 PTZ SDK、串口 VISCA。
- 前瞻限幅、真峰值、EBU R128 响度。
- HEVC over 普通 RTMP（只在增强 RTMP 下尽力而为）。
- 标题包装的完整 `Layer.Composition` / `Storyboard.Animations` 动画引擎；0.9.1 只做静态 `Effect` 子树加现有 reveal 裁剪。
- 推子前 AUX 发送、带独立处理的监听混音。
- A–F 之外的总线，以及每条总线的独立均衡 / 压缩。
- MultiCorder 每目标"是否包含标注"的开关。

## 收尾（已完成）

`CMakeLists.txt` 版本号为 `0.9.1`；`docs/DESIGN.md`、`docs/UI-SPEC.md`、`docs/ARCHITECTURE.md` 的版本抬头与中英双份文档都已更新；README 首段的能力清单改写为 0.9.1；`CHANGELOG.md` / `CHANGELOG.en.md` 新增 0.9.1 段；所有文档顶部统一为 `简体中文 ｜ English` 切换，截图补齐英文版本。逆向分析记录仍然只在 `build/analysis/`，不入库。
