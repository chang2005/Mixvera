# Mixvera 设计说明（0.9.1）

**简体中文** ｜ [English](DESIGN.en.md)

这份文档说明 0.9.1 的界面、主题、调音台、设置界面与输入 / 输出后端的设计依据和实现约定，以及 0.5–0.8 新增的叠加层、转场、标题、竖屏画布、抠像、字幕、标题包装、显示模式、新输入、输入效果、PlayList、输出窗口、预设、快捷键、流 / NDI / DVD / 即时回放 / PowerPoint / 虚拟演播室 / 浏览器输入、MultiCorder、Web 控制器、Tally、脚本、触发器与警报、0.9 的混音总线与带音频输出，以及 0.9.1 的六总线 DSP、Stinger、PTZ、标注、数据源、硬件编码、多路推流与标题 Effect / 区域抠像。配色与控件语义的界面记录见 [UI-SPEC.md](UI-SPEC.md)。

原则只有一句：**界面组织与颜色值保持专业导播软件的惯例，不复制任何专有代码、图标、字体或资源。**

## 设计目标

1. **现场可用**：高频操作（硬切、自动、推子、静音）都在第一屏、单手可及的位置；状态颜色（预览橙、节目绿、录制红）在任何主题下都不变。
2. **专业密度，而不是装饰密度**：主窗体只放少量高频按钮，设置窗体承载全部配置；主窗口只放工作区与常驻状态，低频配置收进设置。
3. **一切主题化**：界面里不出现散落的颜色字面量；所有绘制与 QSS 都读取同一套 token，三套主题共享同一份样式表模板。
4. **诚实**：界面只显示真实存在的数据。电平表跟随真实混音输出；总线没有 EQ / 限幅这类能力时，设置页直接写明边界。

## 主题系统

### 结构

```
theme::Palette（47 个 token + 3 个图标 URL）
        │
        ├─ theme::styleSheet(id)   ← theme_stylesheet.hpp 的 {{token}} 模板
        └─ 自绘控件（stage_view / mixer LevelMeter / ThemePreview）
```

- `ThemeId` 三个取值：`Charcoal`（默认，炭灰表面 + 橙色控制强调）、`Yami`（蓝灰表面 + 蓝色强调）、`Daylight`（浅色高对比，供明亮导播间）。
- `theme_stylesheet.hpp` 里是一份完整 QSS，颜色、图标全部写成 `{{window}}`、`{{accent}}`、`{{chevronDown}}` 这类占位符；`theme::styleSheet(id)` 一次性替换成对应主题的值。
- 自绘控件不使用字面量：`stage_view.cpp` 的监视器底色、预览/节目标题条，`mixer_panel.cpp` 的电平表渐变，`settings_dialog.cpp` 的主题缩略图，都调用 `theme::palette()`。

### 关键 token

| Token | Charcoal | Yami | Daylight | 用途 |
| --- | --- | --- | --- | --- |
| `window` | `#1E2328` | `#13141A` | `#EEF1F5` | 主窗口底色 |
| `surface` | `#262C33` | `#1D1F26` | `#F7F9FB` | 面板、卡片 |
| `raised` | `#333B44` | `#272A33` | `#DCE3EB` | 按钮、输入条底 |
| `field` | `#1A1F24` | `#101116` | `#FFFFFF` | 输入框、下拉框 |
| `monitor` | `#0B0D12` | `#08090C` | `#0B0D12` | 监视器画面底（三主题都保持近黑） |
| `border` / `borderStrong` | `#3E4853` / `#4A5561` | `#323540` / `#3C404D` | `#C7D0DB` / `#AEB9C6` | 描边；`borderStrong` 用于推子槽等需要清晰边界的部件 |
| `text` / `textMuted` | `#E7EAED` / `#8E98A3` | `#E1E1E1` / `#969696` | `#1B2430` / `#5F6C7B` | 正文 / 次要说明 |
| `accent` / `accentHover` | `#FF8C00` / `#FFB45C` | `#284CB8` / `#476BD7` | `#C2410C` / `#EA580C` | 主按钮、选中、焦点 |
| `preview` | `#FF8C00` | `#F59E0B` | `#C2410C` | 预览标题条与 PVW 状态 |
| `program` | `#006400` | `#15803D` | `#15803D` | 节目标题条与 PGM 状态 |
| `danger` | `#C01C37` | `#C01C37` | `#B91C1C` | 录制、ON AIR、危险操作 |
| `meterLow/Mid/High/Peak` | `#25A231` / `#37D247` / `#E5AF24` / `#C01C37` | 同左 | `#16A34A` / `#22C55E` / `#D97706` / `#DC2626` | 电平表分段 |
| `onAccent` / `onPreview` / `onProgram` | `#14181C` / `#14181C` / `#FFFFFF` | `#FFFFFF` / `#14181C` / `#FFFFFF` | `#FFFFFF` ×3 | 强调色上的文字；橙色底在深色主题上用深色字，浅色主题用白字 |

Yami 的 `#13141A`、`#1D1F26`、`#272A33`、`#284CB8`、`#C01C37`、`#37D247`、`#E5AF24` 是蓝灰主题的三级表面与强调色。Charcoal 的窗口、转场面板与信号色取自专业导播软件的常见深色惯例（见 UI-SPEC 的布局与配色章节）。

### 图标

勾选框与下拉/微调箭头各有一份深色版（`check.svg`、`chevron-down.svg`、`chevron-up.svg`，用于 Charcoal）与浅色版（`*-light.svg`，用于 Yami/Daylight），由 `Palette::checkIcon` / `chevronDown` / `chevronUp` 指向 `:/icons/…`。图标是自绘 SVG，没有取用任何第三方资源。

### 运行顺序

1. `main.cpp` 读 `--theme`，其次环境变量 `MIXVERA_THEME`，写入 `qApp` 属性 `mixvera/theme`（可为空）。
2. `MainWindow` 构造时先取该属性，为空再读 `QSettings` 的 `ui/theme`，仍为空则 Charcoal。
3. `applyTheme(id)` 调用 `theme::setTheme` 与 `setStyleSheet(theme::styleSheet(id))`；打开设置对话框时主题可实时预览，取消则恢复进入前的主题。
4. 接受设置后写回 `ui/theme`。生效时立即对主窗口与输出画布重设样式表。

键别名：`daylight` 与 `light` 等价，其余一律回退 Charcoal。

## 主窗口布局

默认 1600×960，最小 1280×760。

| 区域 | 尺寸 | 内容 |
| --- | --- | --- |
| 顶栏 | 高 44 | 品牌、预设快捷（新建 / 打开 / 另存为 / 最近）、工程名、场景 / 调音台开关、设置 / 全屏、REC / STREAM 胶囊 |
| 场景 / 来源栏 | 宽 220–320，可收起 | 场景列表 + 图层列表（显隐、上移/下移、移除） |
| 预览监视器 | 弹性 | 橙色标题条 `PREVIEW` |
| 转场列 | 固定 164 | 快速播放 / 硬切 / 自动 / 淡入淡出 / 混合 / 划像 / 立方缩放 / 缩放 / 飞入 / FTB / 四个转场槽 / 横向 T-BAR / MIX 读数 / 时长 |
| 节目监视器 | 弹性 | 绿色标题条 `PROGRAM` |
| 调音台 | 宽 280–520，可收起 | 见下一节 |
| 输入条 | 固定高 246 | 208×190 卡片：缩略图、编号、名称、关闭 / 快速播放 / 硬切 / 循环、叠加层 1–4 / 音频 / 属性；分类筛选与搜索 |
| 功能栏 | 固定高 58 | 添加输入、录制、外部输出、推流、多路录制、播放列表、叠加、快照；右侧叠加层 1–4 与预览叠加 |

监视器之间的间距 6 px，同一行内左右对称；预览/节目标题条用信号色，正文用 `onPreview` / `onProgram` 保证对比度。

## 调音台

通道条模型（名称 → 推子 → 电平/数值 → 静音/监听）按竖向条形态排布。面板头部是 `AUDIO MIXER` 标题、当前音频设备胶囊（过长时省略到 176 px）和 SOLO 计数胶囊。

每条通道（宽 74 px）：

1. 两位编号（`01`、`02`…，按有音频的输入顺序）
2. 省略到 64 px 的输入名（完整名在 tooltip）
3. 当前增益 dB 文本（`-60` … `+12`，0 显示 `0.0`）
4. 竖向推子 `QSlider#channelFader`，范围 -60…+12 dB，双击复位到 0 dB
5. `M` / `S` 两个 28×20 切换按钮（静音 / 独奏）

主通道（固定宽 96 px）：`MASTER` 标题、带刻度的电平表（0 / -6 / -12 / -24 / -48）、峰值保持线、dB 读数、主推子（-60…+12 dB，双击复位）、`M` 静音、`PGM` 标签。表体渐变按电平分段（绿 → 黄 → 红），刻度文字用 `textMuted`。

每条通道条在名称与 dB 之间加了一块 48 px 峰值表（0.9），与主表共用 `LevelMeter` 与同一套弹道。

0.9.1 在条带下方补了两块（都在原有宽度内，不改变 74 px 通道宽）：

- **DSP 按钮**：打开该通道的 DSP 编辑器（`AudioDspPanel`），处理链启用期间按钮保持点亮。编辑器只编辑参数副本，确定后写回工程。
- **PGM / AUX 路由行**：六个小按钮 `PGM`、`1`–`5`，对应 `mixerMask` 的六位。按下的位决定这个输入进入哪几条总线；任何组合都允许，包括「只进 AUX 2、不进 PGM」。
- **AUX 发送机架**：主通道右侧固定五列，每列一个发送电平和静音，以及自己的峰值表。标签写明「推子后、主推子前」。

面板底部说明：节目混音把每个可听输入求和后随视频一起录制，AUX 1–5 把路由到它们的输入送到推子后、主推子前。

数据流：`AudioService` 维护每输入通道的 gain/mute/solo，`MixerPanel` 只发 `gainChanged` / `muteChanged` / `soloChanged` / `masterGainChanged` / `masterMuteChanged` 信号；`MainWindow` 把 gain/mute 写回 `InputDescriptor`（随工程持久化）并调用服务，solo 只作为监听状态存在；主增益与主静音写入 `AppSettings`。独奏时非独奏通道条变暗（`channelStrip[dimmed="true"]`），头部出现 `SOLO n` 胶囊。

真实电平来自 `AudioEngine::masterLevelDb()` 与 `channelLevels()`：每 20 ms 混音 tick 更新，带 150 ms 峰值保持与 6 dB/tick 回落；没有可听输入时显示 `-∞`，不会用动画伪造电平。

## 设置界面

1000×660，最小 880×560。左侧 178 px 导航 + 右侧 `QStackedWidget`，页脚左侧显示版本，右端是主按钮「确定」与次按钮「取消」（不随平台改变位置）。

| 页 | 内容 |
| --- | --- |
| 显示 | 主题卡片 ×3（含实时缩略图与说明）、总线颜色预览、跟随系统语言 / 简体中文 / English、启动时恢复上次会话 |
| 输出 / I / SRT | 显示模式（横屏 / 竖屏）、画布预设、宽×高、帧率、宽高比、输出尺寸、RTMP / SRT 服务器与串流密钥 |
| 选项 | 输入默认值（Alpha / 隔行 / 自动加入场景 / 自动预览）与 PlayList、MultiCorder 说明 |
| 性能 / 解码器 | 预览与缩略图帧率；ffmpeg 硬件加速（自动 / 软件 / D3D11VA / CUDA / DXVA2 / QSV）、ffmpeg 路径与 NDI 运行库状态 |
| PTZ | VISCA over IP 摄像机地址与端口、当前状态、打开 PTZ 控制…；预置位说明（按住 Shift 单击保存，单击调用） |
| 数据源 | 命名值列表与「编辑数据源…」入口；说明 `{{name}}` 绑定、取数失败保留上次值并标记过期 |
| 音频 DSP | 处理链顺序与各段参数说明、噪声门与压缩器行为、六条总线规则、录制来源总线下拉 |
| 音频输出 | 电平表输入设备、监听输出设备、监听开关与电平；PROGRAMME BUS 卡片：主增益、主静音、是否写入录制与推流 |
| 网络控制器 / Tally 灯 | HTTP 端口、LAN、Token 与遥控地址；UDP / TCP / 串口 Tally、波特率与测试消息 |
| 触发器 / 脚本 / 警报 | 规则表；JavaScript 编辑器、运行与示例；警报文字、时长、层（1–4）、颜色与测试 |
| 录制 | 录制目录、容器（MP4 / MKV）、码率与容错 MP4（后两项在高级设置中显示） |
| 推流目标 | 目标列表与「编辑推流目标…」入口；协议 × 编码矩阵与编码器降级说明 |
| 外部输出 | 目标显示器、总在最前、隐藏光标 |
| 音频 | 输入设备、采样格式、监听说明与当前限制 |
| 快捷键 | 可编辑动作表、按键查找、恢复默认；`OK` 前检测重复绑定 |
| 关于 | 版本、Qt、编译器、平台、工程主页、许可、设计参考 |

页脚左侧显示版本与「导入… / 导出… / 默认值」，中间状态提示，右侧「显示高级设置」与主 / 次按钮。导入 / 导出使用 JSON，覆盖主题、语言、画布、录制、外部输出、推流、快捷键与 `AppSettings`（输入默认值、性能、解码器、音频、Web、Tally、触发器、脚本、警报）。

交互约定：

- 主题卡片选中即预览：对话框发 `themePreviewRequested`，主窗口立即套用；取消恢复进入时的主题。
- 语言只在接受后写入 `ui/language`，下次启动生效；当前选择存 `ui/language` 的值，留空表示跟随系统。
- 「跟随系统语言」是真实设置：启动时语言为空的路径用 `QLocale::system().language() == QLocale::Chinese` 决定是否加载 `zh_CN`。
- 「启动时恢复上次会话」写入 `ui/restoreSession`；关闭后 `MainWindow` 不再恢复 `project.json`。

## 语言与翻译

- 所有 `tr()` 的 context 必须是 `mixvera::ui::类名`（Qt 运行期按命名空间+类查找）。
- 主题名与描述位于 `theme.cpp`，不是 QObject，用带字面量的 `QCoreApplication::translate("Theme", "…")` 让 lupdate 能提取。
- 文案 966 条（0.8 起），`.ts` 全部完成，`.qm` 经 `translations.qrc` 内嵌，发布时无需额外文件。
- 术语采用专业导播软件的通行中文说法：硬切 / 淡入淡出 / 划像 / 推流 / 录制 / 调音台。

## 截图与验收命令行

界面状态可以完全用命令行复现，这也是截图与回归检查的方式：

| 参数 | 作用 |
| --- | --- |
| `--theme charcoal\|yami\|daylight` | 指定主题（等价 `MIXVERA_THEME`） |
| `--lang zh_CN\|en` | 指定语言（等价 `MIXVERA_LANG`） |
| `--canvas WxH` | 启动时覆盖画布尺寸（如 `1080x1920`） |
| `--mode landscape\|portrait` | 启动时切换画布方向（保留长短边） |
| `--show-mixer` | 启动即展开调音台 |
| `--no-restore` | 忽略上次会话，使用默认工程 |
| `--screenshot <path>` | 延时后保存主窗口截图并退出 |
| `--settings-screenshot <path>` | 打开设置对话框、截图并退出 |
| `--settings-page N` | 配合上一项，选中第 N 个导航页（0 起） |
| `--add-input-screenshot <path>` | 打开 Input Select、截图并退出 |
| `--add-input-category N` | 配合上一项，选中第 N 个输入类型（0 起） |
| `--add-input-details N` | 配合上一项，选中第 N 个详情页签（0 = 抠像，1 = 输入效果） |
| `--screenshot-delay <ms>` | 截图前的等待时间（默认 1500） |

`tests/ui/test_ui_smoke.cpp` 覆盖主题：三套样式表非空、无残留 `{{token}}`、互不相同、键别名正确，以及 `mixvera/theme=daylight` 时主窗口样式表确实包含浅色底色。

## 主题、调音台与设置对照（0.4 增量）

| 设计点 | 依据 | 落点 |
| --- | --- | --- |
| 三套主题、蓝/橙两套强调色 | 专业导播软件的深色界面惯例 | `theme.cpp` |
| 浅色高对比主题 | 浅底 + 深字 + 深强调的浅色主题分类思路 | `theme.cpp` 的 Daylight |
| 通道条：名称 / 推子 / 电平 / 静音 | 混音器通道条的通行语义 | `mixer_panel.cpp` |
| 竖向条与数值刻度 | 竖向调音台形态 | 同上 |
| 设置左侧分类导航 | 「常规/视频/音频/输出/快捷键/关于」的分类 | `settings_dialog.cpp` |
| 主题选择即时预览 | 外观设置的实时预览方式 | `SettingsDialog::themePreviewRequested` |
| 主窗体低频按钮、设置承载配置 | 高频操作在主窗体、配置在设置的分层 | 主窗口 / 设置的信息分层 |

## 0.5 增量：叠加层、转场与标题

0.5 的功能范围来自下游叠加层与标题控制的通行导播语义；界面上不引入任何第三方视觉元素。

| 设计点 | 依据 | 落点 |
| --- | --- | --- |
| 4 路下游叠加层，位于转场后、FTB 前 | 下游键总线语义 | `OverlayLayer`、`Compositor::applyOverlays`、页脚 OVERLAY 1–4 |
| 预览叠加开关 | 预览叠加语义 | 页脚 `PVW OVL` 复选框 |
| 每层可指定任意输入、独立开关 | 叠加层通道语义 | 页脚按钮（点击开关、右键换输入）与输入条右键「叠加层」子菜单 |
| Fly / Cube 转场 | 3D 运动转场 | `TransitionKind` 扩展、`Compositor::mix`、转场栏 2×3 网格 |
| 标题预置：全屏 / 下三分之一 / 倒计时 / 比分牌 | 标题控制语义 | `TitleProvider` 四种绘制、`AddInputDialog` 标题页 |
| 倒计时开始 / 暂停 / 重置 | 计时控制 | 输入条右键「标题控制」子菜单；运行参数（end/remaining/paused）随工程保存 |
| 比分递增 / 递减 | 比分控制 | 同一子菜单的「主队/客队得分 ±1」 |
| 截图（含叠加与 FTB 的节目输出） | 节目快照 | 页脚「快照」按钮、输出菜单、`Ctrl+Shift+P` |

叠加层像素流程刻意保持简单：预览与节目先各自 `renderInput`，转场混合后按 1→4 的顺序把每层以 `drawCover` 铺满画布，最后 FTB。录制与推流收到的就是这条链路的输出。

## 0.6 增量：竖屏画布、抠像与字幕

0.6 的三项能力都接在已有管线上，没有引入新窗口、新依赖或专有格式。

### 画布方向

- `Project::canvas` 是唯一尺寸来源；`MainWindow::setCanvasSize(width, height, persist)` 负责钳制（宽 320–7680、高 180–4320）、写回工程、通知 `Compositor`、刷新监视器，并按需保存。
- `Compositor::sync()` 在输入变化时通过 `SourceProvider::setCanvasSize(QSize)` 把画布尺寸下发给每个 provider；标题据此计算 `unit = 画布宽 / 1280`，字体、内边距、卡片与滚动速度都随画布缩放。
- 「视图 → 竖屏画布」不写死 1080×1920，而是交换当前工程的长短边，因此 720p 工程会得到 720×1280；再次选择恢复横屏。
- 录制、推流与快照直接消费合成器输出，画布一变，输出尺寸随之变化。`SettingsDialog` 的视频页与 `--canvas` 是两个入口；`--canvas` 只在本次运行覆盖，不主动保存，但退出时的会话保存仍会把当前画布写入 `project.json`。

### 蓝 / 绿幕抠像

参数存放在 `InputDescriptor::params`，随工程序列化：

| 参数 | 含义 | 默认 |
| --- | --- | --- |
| `chromaEnabled` | 是否开启 | 关 |
| `chromaColor` | 键色，预设绿 `#00ff00` / 蓝 `#0000ff`，也可任意 | 绿 |
| `chromaSimilarity` | 键色容差，0–100 | 35 |
| `chromaSmoothness` | 边缘羽化，0–100 | 18 |
| `chromaSpill` | 溢色抑制，0–100 | 60 |

- 支持屏幕、窗口、摄像头、图片、视频五类输入；标题、纯色、测试图案与场景不显示抠像入口。
- `Compositor::refresh()` 在缓存帧之后调用 `applyChromaKey()`。算法比较归一化 RGB 色度而不是原始 Cb/Cr：暗部绿幕与亮部色度相同，褶皱和阴影能一起键掉。
  - `threshold = 0.03 + similarity × 0.0055`；距离不超过阈值的像素 alpha 归零。
  - `feather = 0.004 + smoothness × 0.0022`；阈值与阈值 + 羽化之间用 smoothstep 过渡。
  - 绿键 / 蓝键时按 `spill` 把主通道压向另外两个通道的最大值，去掉头发与肩部溢色。
- 输出为预乘 ARGB，场景、叠加层与转场仍然可以直接用 `QPainter` 合成。
- `Compositor::providerParams()` 剔除 `chroma*` 键：调参数不会重建摄像头或采集 provider，画面不闪断。

### 字幕条与滚动字幕

`TitleProvider` 的样式扩展为 `caption` 与 `ticker`：

- **字幕条**：底部安全区（距底 `max(36 × unit, 画布高 4.5%)`）的全宽半透明底板，居中自动换行白字，底板下缘一条强调色线；文字为空时不绘制。
- **滚动字幕**：底部条高 `84 × unit`，文字优先取 `text`，为空时取当前预置句；从右缘进入、按 `tickerSpeed` 像素/秒左移，用 `fmod` 实现无缝循环，条顶一条强调色线。
- `captions` 存多行预置文案，`captionIndex` 指向当前行，`text` 是实际渲染文本。输入条右键「下一句 / 上一句」按行数取模并同时写回 `captionIndex` 与 `text`；「设置字幕文字…」直接改 `text`，`captionClear` 清空。
- 样式、文案、当前行与滚动速度都随工程保存；竖屏下字幕按画布宽度换行，不再被横向工作区裁切。

## 0.6 增量（续）：标题包装与显示模式

0.6 的界面入口只有三处新增：「添加输入」的「标题包装」样式与元素编辑器、输入条右键的标题预置菜单，以及设置 → 视频的「显示模式」。其余变化都在渲染层。

### 显示模式

- 设置 → 视频的画布卡片第一行是 `Display mode`（对象名 `canvasMode`，取值 `landscape` / `portrait`），下面是预设、分辨率与帧率。
- 三个控件互相约束：选竖屏预设会把模式切到竖屏；手改宽高时按 `height > width` 回写模式；方形画布没有方向，切换模式时按 16:9 展开另一条边（1080×1080 → 竖屏 1080×1920，或横屏 1920×1080）。
- 主窗口「视图」菜单提供互斥的「横屏模式 / 竖屏模式」动作（`landscapeAction` / `portraitAction`），与设置、`--mode` 写的是同一份 `Project::canvas`。
- `--mode landscape|portrait` 只覆盖本次运行的画布，不写 QSettings；退出会话保存仍会记录当前画布，与 `--canvas` 一致。

### 标题包装

`TitlePackage` 是只读模型：`load()` 解析一次，`render(canvas, …)` 按任意画布逐帧栅格化。

- **格式**：`.gtzip`（zip 内 `document.xml` + `resources.xml`）用内置只读 ZIP 读取器打开（stored / deflated，拒绝加密、Zip64，单个包上限 64 MB / 2048 项）；散装的 `.xaml` 包装文档与未压缩的包装目录直接读 `document.xml`，图片相对文档目录解析。UTF-8 BOM 与 XML 声明不一致时仍按 UTF-8 解析。
- **缩放**：先 `contain` 到画布，再对竖屏模板常用的 3412×1920 艺术板按高度适配并居中——竖屏 1080×1920 下正好取中间 1080 宽的区域。
- **元素**：容器 `Composition` / `Layer` 递归绘制；`Rectangle`（圆角 / 描边）、`Ellipse`、`Triangle`、`RightTriangle`、`TextBlock`、`Image`、`Ticker`、`QRCode`。容器与叶子都应用 `Opacity`、`Visible`、`Transform Rotate` 与动画状态。
- **画笔**：`Brush Type` 为空时按子节点推断（`Bitmap` 子节点 → 位图，`Stops` / `StartPoint` → 线性渐变）；缺 `Color` 视为透明；色标按 `Position` 稳定排序。
- **动画**：`Storyboard` 按 `Type` 分成入口（空）、`TransitionOut`、`DataChangeIn`、`DataChangeOut`；缺省 `Duration` 0.5 s。`animationFor()` 把 Fade / Fly / Reveal / Expand / ZoomFade / Zoom / Bounce / Rotate 折算为 `AnimationState{opacity, offset, scale, rotation, reveal, revealDirection, scaleAnchor}`，由 `drawNode` 统一应用。
- **时钟**：`titlePackageClockText()` 求值 `{0:...}`；`ClockParts` 解析 .NET 自定义格式（大小写 `H/h`、`m`、`s`、`f/F`、`t/tt`、`d/M/y`、引号 / 转义 / `%`）；倒计时取 `|` 后段，`tt` 为空时去掉前面的空格。
- **二维码**：`qr_encoder.cpp` 独立实现字节模式编码（ECC M、版本 1–10、RS 纠错、格式/版本 BCH、8 种掩码惩罚选择）；渲染 4 模块静区与黑色模块，空内容画红色占位。
- **预置**：输入参数 `titlePreset:<n>:label` 与 `titlePreset:<n>:<fullKey>` 快照全部 `titleText:` / `titleColor:` / `titleImage:`；「下一个 / 上一个」按已有槽位循环，应用前先擦除当前元素覆盖，再写入预置，并记录 `titlePresetChanged`。provider 用该时间戳选择 `DataChangeIn` 并计算 `dataChangeSeconds`。
- **原地更新**：`TitleProvider::update()` 拒绝样式与包装路径变化；其余参数重放后仍保留 `packageClock_`、`tickerClock_` 与 `presetChangedMs_`。`Compositor::sync()` 因此可以在文本 / 颜色 / 图片 / 预置变化时跳过重建，滚动字幕与入场动画不回到起点。

## 0.7 增量：本地导播功能

0.7 的界面增量集中在主工作区、转场列、输入条、Input Select、设置分类与快捷键。

### 主工作区与转场列

- 顶栏压缩到 44 px：左侧品牌与预设快捷按钮，随后是工程名与场景 / 调音台开关；右侧设置、全屏、REC / STREAM 胶囊。低频文件命令收进菜单，顶栏只保留高频入口。
- 转场列宽 164 px，纵向排列：快速播放、硬切、自动、当前转场（Fade / Merge / Wipe / CubeZoom）与紧凑的 Zoom / Fly、FTB、四个转场槽、横向 T-Bar、MIX 读数与时长。`快速播放` 调 `Compositor::restart()`，只重置预览输入的播放位置。
- AUTO 的完成检查在采样总线之前；到达 100% 立即 `take()` 并归零位置，结束帧按新节目渲染，不出现旧画面闪回。
- 输入条卡片 208×190：缩略图 198×104，第一行关闭 / 快速播放 / 硬切 / 循环，第二行叠加层 1–4 / 音频 / 属性。叠加层按钮按 `Project::overlays` 点亮，循环 / 静音写回输入参数。
- 页脚顺序对齐导播工作流：添加输入 / 录制 / 外部输出 / 推流 / 多路录制 / 播放列表 / 叠加 / 快照；右侧保留叠加层 1–4 与预览叠加开关。

### Input Select

- 左侧 184 px 类型列表 + 右侧设置页 + 底部「抠像 / 输入效果」页签；0.8 起 21 个类别全部可用，「确定」只在必填项为空时禁用。
- 视频页支持最近文件（`QSettings` `inputs/recentFiles`，最多 12 条）、Alpha、隔行、数量 1–99 与清除；数量由 `MainWindow::onAddInput()` 批量创建，名称自动追加序号并避开已有名称。
- 类型覆盖视频、摄像头、屏幕 / 窗口采集、图片、照片、图片序列、视频播放列表、视频延迟、标题、纯色、测试图案、DVD、NDI、流 / SRT、即时回放、PowerPoint、虚拟演播室、网页浏览器、视频通话与 Zoom；后九类在 0.8 接入真实后端。
- 抠像页只在支持的输入上启用；标题等不支持抠像的类型自动切到「输入效果」。输入效果按行分组：Position、Crop、Border、Colour、Category，数值用紧凑 `QSpinBox`。
- 效果属于输入而不是场景项：同一个输入放进多个场景时效果一致；场景项的 `x/y/width/height/opacity` 仍负责场景内布局。属性对话框复用 Input Select，锁定类型与数量。

### 页脚、Output 与 View

- 页脚新增 `PlayList` 与 `External` 按钮：前者打开播放列表，后者开关第二屏；`External` 的提示写明 `Ctrl+E`。
- Output 菜单新增 Recording Information、External Output（可勾选）、PlayList（`Ctrl+L`）、PlayList Next / Previous / Stop、Overlay Settings。
- View 菜单新增 MultiView 勾选项；窗口关闭时动作自动取消勾选。
- 逐层叠加设置用单一对话框 + 图层下拉，避免 4 个重复页面；PIP 几何用 0–100% 相对画布，自动隐藏用秒数，0 表示直到手动关闭。

### 预设与快捷键

- 文件菜单按使用频率排列：New / Open / Save / Save As → Open Recent / Open Last Preset / Set Preset Folder → Settings → Exit。最近预设显示文件名、悬停显示完整路径，超过 10 个自动淘汰。
- 保存语义在标题栏体现：只有已命名预设且存在未保存更改时显示 `*`；未命名工程仍写会话文件，关闭不询问。关闭 / 新建 / 打开前统一走 `maybeSavePreset()` 三选一。
- 快捷键页由只读表改为 `QTableWidget` + `QKeySequenceEdit`：每个动作一行，顶部可按按键查找并选中对应行，底部恢复默认。冲突检测在 `accept()` 中完成，重复组合会指出两个动作名并拒绝关闭。
- 快捷键 id 稳定（`project.save`、`switch.cut`、`output.external` 等），QSettings 键为 `shortcuts/<id>`；菜单文字与设置页标签分开，菜单保留 `&` 助记符。

### 输出窗口

- External Output 是无边框全屏窗口，不抢主窗口的菜单与快捷键；Esc 只关闭输出窗口。屏幕选择在设置 → 输出中持久化，`Auto` 优先第二显示器，单屏时回退主屏。
- MultiView 固定为顶部 Program / Preview 两个大画面 + 下方 4 列网格；没有信号时画 “No signal”，窗口隐藏时不刷新，避免无谓合成。

## 0.8 增量：补齐输入、输出与控制

0.8 的目标不是再加一层占位，而是把 0.7 明确标为「未实现」的入口全部接到可运行后端；设计原则仍是优先复用已有 Qt / ffmpeg / Win32 能力，不引入厂商 SDK、不复制闭源运行时。

### 输入来源

- **ffmpeg 类**：流 / SRT 与 DVD 共用 `FfmpegVideoProvider`。参数先拼 `scale / pad / fps` 滤镜，再输出 `rawvideo bgra`；`url` 与 `file` 只作为 ffmpeg 参数，不经过 shell。断线重连由 `loop` 参数控制，解码器加速从 `AppSettings::decoderHwAccel` 读取并映射为 `-hwaccel`。
- **NDI**：`ndi_runtime` 用 `QLibrary` 动态解析 NDI 5/6 的稳定 C ABI，避免把 SDK 头文件或 DLL 放进仓库。搜索顺序为 `MIXVERA_NDI_RUNTIME`、`NDI_RUNTIME_DIR`、标准 NDI Runtime 安装路径；只加载 `Processing.NDI.Lib.x64.dll`。接收端优先 BGRA / BGRX，UYVY 在 CPU 上按 BT.601 转换。
- **即时回放**：`programReplayBuffer()` 是进程级单例，主窗口在 tick 中把节目帧压成 JPEG（10 fps、960×540、质量 76）。`ReplayProvider` 只读快照并按速度 / 循环播放，不再复制一份历史，避免多输入叠加时内存翻倍。
- **PowerPoint**：`QProcess` 调 PowerShell + COM `Presentation.Export(folder, "PNG", 1920, 1080)`，导出完成后按幻灯片间隔读取 PNG；导出在后台进程完成，UI 线程只轮询结果。没有 Office 时在输入条显示错误，不阻塞主窗口。
- **虚拟演播室**：`VirtualSetProvider` 内部完成摄像头取帧、色度键控和背景合成，因此 `Compositor` 跳过该类型的二次抠像；背景图与主持人缩放属于 provider 参数。
- **浏览器 / 视频通话 / Zoom**：用 Edge `--app=<url>` 打开独立窗口，按进程树找到窗口句柄，`PrintWindow(PW_CLIENTONLY | PW_RENDERFULLCONTENT)` 抓客户区。它是窗口捕获而不是 CEF 嵌入，因此不需要 Qt WebEngine，也不增加安装体积；代价是窗口必须可见。

### 输出、控制与设置

- **MultiCorder**：每个勾选输入对应一个 `Recorder`，主窗口每 tick 用 `renderInputFrame()` 取该输入的独立画面并 `submit()`；文件名包含输入名、时间戳和编号，避免同名覆盖。停止时逐个关闭写管道。
- **SRT 输出**：`Recorder::startStreaming()` 按 URL 选择容器复用器：`srt://` / `udp://` / `rist://` → `mpegts`，`rtsp://` → `rtsp` + TCP，其余 → `flv`；不依赖 libsrt 的 C++ API，直接复用 ffmpeg 的协议层。
- **Web 控制器**：本机 Qt 缺少 HttpServer 所需的 WebSockets，因此用 `QTcpServer` 实现最小 HTTP/1.1：读取请求头、Content-Length 与表单体，统一返回 `Content-Length` 后关闭连接。状态与命令通过 `std::function` 回调注入，传输层不依赖 `MainWindow`。
- **Tally**：UDP 直接 `writeDatagram`；TCP 非阻塞连接，断开时排队写入；串口用 `QSerialPort`。三路共用换行文本协议，状态去重避免每 tick 重发。
- **脚本**：`QJSEngine` 只暴露白名单 `Q_INVOKABLE` 方法；`ScriptRunner` 显式 `CppOwnership`，防止无父对象被 JS 引擎回收。脚本错误回传行号，不中断演出。
- **触发器与警报**：`AppSettings::ActivatorRule` 把事件名映射到 `performCommand()`；`AlertOverlay` 用 `QPainter` 按警报层（1 = 顶部，4 = 底部）绘制横幅并按剩余时间淡出，不修改工程。
- **设置应用**：`AppSettings` 是唯一持久化入口；`MainWindow::applyAppSettings()` 根据新值重启 Web / Tally / 音频监听、调整 tick 间隔与缩略图节流。设置对话框只编辑副本，确定后才写入并应用。

### 测试

- `mixvera_new_services_tests` 覆盖 AppSettings JSON 往返与边界夹紧、ReplayBuffer 的帧率限制 / 淘汰 / 解码、Web 控制器的鉴权 / 状态 / 命令 / 表单体、Tally UDP 报文与重连重发、脚本宿主调用与错误、警报分层绘制，以及设置对话框 16 页和 AppSettings 控件往返。
- Input Select 回归测试遍历 21 个类别，断言全部可用、描述符种类与列表元数据一致，并验证流 URL 与浏览器 URL 写入参数。

## 0.9.1 增量：DSP、Stinger、PTZ、标注、数据源与多路推流

设计原则没变：**界面只显示真实存在的数据**，所以这一版所有新控件都对应真实后端，做不到的写进「明确不做」。

### 音频：六总线与处理链

- **为什么是六条**：`AudioChannelState::mixerMask` 早已存在但未被消费，正好六位。0.9.1 把它定义成 PGM + AUX 1–5，没有新增存储字段，旧工程读进来就是「全部进 PGM」。
- **为什么处理链在输入侧**：总线级处理需要每总线一套状态与 UI，而现场最常调的是「这个话筒太闷 / 太吵」。输入侧一次实现，AUX 与 PGM 都受益。
- **为什么是 20 ms 块**：沿用 0.9 的 tick。参数按块生效、推子按块做线性斜坡，既没有 zipper 噪声，也不用把 DSP 挪到音频线程。压缩与噪声门的包络仍逐采样，因此起控 / 释放时间是真的。
- **为什么没有前瞻**：前瞻会给混音引入固定延迟，A/V 就对不齐。限幅器改成零延迟反馈式，代价是理论上会瞬时过冲一个采样，实践上 −0.5 dBFS 留了余量。这一点直接写在设置页的说明里，而不是藏着。
- **计量为什么分推子前后**：推子前能看到「源有多热」，推子后能看到「送出去多热」，压缩器增益衰减单独显示——三者是调音时的三个不同问题。

### 转场：Stinger

- 切入点是**片段内的毫秒数**，不是百分比：剪辑师知道「第 12 帧全黑」，不知道「38%」。
- 时序复用 `TransitionService` 的单一 `position`，`release()` 用槽位切入点判定完成，因此不会和 0.5 阈值打架，也不需要第二个定时器。
- 解码器单独写：既有两条路径都丢 alpha（一条读成 `RGB32`，一条固定 `bgra`），复用它们等于没有透明区域。新解码器向 ffmpeg 要 `rgba`，再对黑底做亮度键控兜底，覆盖「导出的是普通 RGB 片段」。
- 片段音频默认静音：现场 Stinger 通常配独立音效，混进节目总线反而要再关一次。

### PTZ：只做 VISCA over IP

- 只做 UDP 52381：它是唯一在消费级与专业摄像机上都广泛可用、且不需要厂商 SDK 的协议。ONVIF 需要 SOAP + WS-Discovery，串口 VISCA 需要 RS-232 硬件，两者都写进「明确不做」。
- 同时只有一条命令在飞：摄像机处理不过来会丢命令，按回包节流比按时间节流可靠。
- 预置位存进工程而不是摄像机：工程跟着演出走，换一台同型号摄像机时预置位仍然有意义。

### 标注

- 笔画存**归一化节目坐标**：画布从 1920×1080 切到 1080×1920、窗口缩放、PGM / PVW 互换，笔画都还在原来的画面上。
- 画在叠加层之上：它是对最终画面的批注，不是节目内容。
- **不进入 MultiCorder**：多路录制是「每个输入的干净画面」，批注不该污染素材。这条写进「明确不做」的对称项。
- 鼠标映射要拒绝黑边：监视器按比例留黑边，点在黑边上不应该在画面角落留一笔。

### 数据源

- 用现有的 `titleText:` 键加 `{{name}}`，不引入 `DataFlags`：标题绑定机制已经存在，加一层新机制只会让两套并存。
- 一个 tick 检查所有来源，不是每个来源一个定时器：记分牌可能有十几个来源，十几个定时器没有必要。
- 失败保留上次值并标记过期：直播里一个冻结的数字远好过一行错误文本。
- 间隔下限 250 ms：对自家 HTTP 服务每秒四次以上轮询是自我 DoS，不是功能。

### 编码与多路推流

- 探测与初始化分开：`ffmpeg -encoders` 列出 NVENC 不代表这台机器的驱动能用。流程是探测 → 尝试 → 校验首包 → 降级，降级原因必须在界面上说出来。
- 每目标一个工作线程 + 有界队列：0.8 的 `bytesToWrite()` 静默跳过在多目标时会造成逐目标 A/V 漂移，背压 + 丢帧计数把问题变成可见的指标。
- 协议 × 编码矩阵在对话框里强制：HEVC + 普通 RTMP 直接灰掉，而不是让用户推出去再失败。

### 标题 Effect 与区域抠像

- `QGraphicsEffect` 在 `QPainter → QImage` 这条路径上不生效，所以手写可分离卷积；预乘 alpha 必须先除后乘，否则边缘发暗——这是这一版最容易写错的地方，有专门的测试用例。
- 三层性能保护（包围盒、降采样、静态缓存）是「能开」和「敢开」的区别：静态标题在整段播出里只算一次。
- 区域抠像的三个参数全部以 `chroma` 开头，因此自动落在 `providerParams()` 的剔除列表里，拖参数不会重建采集设备——这是 0.6 就定下的规则，新参数必须遵守。

### 测试

- 新增十个测试目标，每个领域一个，失败时能直接看出是哪个领域；`mixvera_new_services_tests` 改为断言 20 个设置页及其固定顺序。

## 边界

- NDI 输入要求系统已安装 NDI 5/6 Runtime；Mixvera 不捆绑、不下载运行库，未安装时只显示占位。DeckLink / AJA / Magewell 仍需要厂商 SDK 与硬件。
- 浏览器、视频通话与 Zoom 输入是 Edge 应用窗口捕获，必须保持窗口可见；最小化、关闭或被完全遮挡时可能停止更新。
- PowerPoint 输入要求本机安装桌面版 PowerPoint；导出是异步的，切换演示文稿后需要等待首轮 PNG 导出。
- MultiCorder 每路独立编码，CPU / 磁盘占用随勾选数量线性增长，且不包含标注。即时回放固定 10 fps、最长 30 秒、960×540，不提供多通道或标记时间线。
- Web 控制器是明文 HTTP，没有 TLS；启用 LAN 时必须设置 Token，或只在本机监听。Tally 为换行文本协议，不支持 MIDI / GPI 硬件。
- 混音没有前瞻限幅、真峰值与 EBU R128 响度；A–F 之外没有更多总线，总线本身也没有独立均衡 / 压缩。推子前 AUX 发送与带独立处理的监听混音未实现。
- 没有为高 DPI 单独提供图标位图；SVG 图标由 Qt 缩放。
- Daylight 主题下监视器仍为近黑底，这是刻意的：节目画面不应因为界面主题变亮而失真。
- 叠加层支持全屏与画中画、几何、透明度、平移 / 缩放 / 旋转、边框与自动隐藏；Stinger 是转场而不是叠加层，逐层效果动画与拖动编辑仍未实现。需要复杂布局时把内容放进场景再作为叠加输入。
- 输入效果在 UI 线程逐像素处理；1080p 30 fps 下全开裁剪 / 调色 / 锐化会明显增加 CPU。中性参数提前返回，但 4K 或多路同时开效果仍可能掉帧。
- 倒计时走真实时钟（`countdownEnd` 时间戳），暂停/恢复会换算剩余毫秒；标题包装的倒计时字段使用 `|` 后的格式段。
- 抠像支持整幅 / 矩形 / 多边形区域，但没有 AI 抠像；光线复杂时靠相似度 / 平滑度 / 溢色三个参数手动调。
- 标题包装只读：支持包装文档的常用子集（元素、画笔、Storyboard、Ticker、时钟、QR）与 `Effect` 子树（模糊 / 阴影 / 发光 / 斜切 / 翻转），但不实现完整的 `Layer.Composition` / `Storyboard.Animations` 动画引擎与 `DataFlags` 数据绑定，也不读取 `.pag` / `.vzae` 特效字幕、`.mov` 透明动画或在线标题；Mixvera 不写回 `.gtzip`。
- PTZ 只做 VISCA over IP（UDP 52381）：不支持 ONVIF、厂商 SDK 与串口 VISCA。
- 标注不进入 MultiCorder；「每目标是否包含标注」留给后续版本。
- HEVC 可用在 SRT / UDP / RTP，RTMP 下需启用增强 RTMP（尽力而为）。
- 包装文本按 Qt 字体度量排版；模板引用的字体缺失时回退到系统字体链，换行与字距可能略有差异。
- 竖屏只改变画布方向，工作区仍是横向双监视器；不提供界面布局模式切换。
- 不复制任何第三方软件的 QSS 全文、图标、字体、语言包文本、窗体坐标或标题模板。
