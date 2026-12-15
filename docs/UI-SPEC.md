# Mixvera 界面规格

**简体中文** ｜ [English](UI-SPEC.en.md)

这份文档记录 Mixvera 的界面布局、配色与术语约定，覆盖 `0.3.0` 布局、`0.4.0` 主题 / 调音台 / 设置界面、`0.5.0`–`0.6.0` 叠加层 / 转场 / 标题 / 竖屏画布 / 抠像 / 字幕 / 标题包装、`0.7.0`–`0.8.0` 的工作区、Input Select、设置分类与控制界面，`0.9.0` 的混音总线电平与主输出控制，以及 `0.9.1` 的六总线调音台、Stinger 转场、PTZ / 数据源 / 推流目标设置页与标注工具条。实现约定（token 表、尺寸、交互）另见 [DESIGN.md](DESIGN.md)。

## 主窗口布局与配色

主工作区的结构自 0.3 起稳定：

- 顶部菜单与工具栏；右端是 `REC` / `STREAM` 状态区
- 主工作区从左到右：**预览监视器**（橙色标题条）→ **竖向转场控制列** → **节目监视器**（绿色标题条）
- 转场列自上而下：快速播放、`硬切`、`自动`、转场类型、`FTB`、转场槽 1–4、横向 `T-Bar`、MIX 读数与时长
- 底部**横向输入条**：每块输入带缩略图与标题条，PGM 绿、PVW 橙；上方有分类标签与搜索框
- 输入条下方是功能栏：`添加输入`、`录制`、`外部输出`、`推流`、`多路录制`、`播放列表`、`叠加`、`快照`
- 最底部是状态栏

Charcoal 主题的主要颜色：

| 区域 | 颜色 |
| --- | --- |
| 主窗口背景 | `#1E2328` |
| 转场面板 | `#404B56` |
| 输入条 / 页脚 | `#293038` |
| 状态栏 | `#0A0F14` |
| 预览标题条 | `#FF8C00` |
| 节目 / PGM 标题条 | `#006400` |
| 分类标签（紫 / 深蓝） | `#800080` / `#191970` |

采用：预览左、节目右，中央 164 px 竖向转场列；底部横向输入条 + 页脚；场景/来源与调音台为可收起的侧栏；顶栏保留品牌、工程名、面板开关、设置、全屏、REC/STREAM。这些值写入 `theme.cpp` 与 `stage_view.cpp`；预览橙 / 节目绿是导播信号色的通行惯例。

## 0.4：主题、调音台与设置

### 主题

| 主题 | 设计 | 采用方式 |
| --- | --- | --- |
| Charcoal | 炭灰三级表面 + 橙色控制强调 | 默认主题的窗口、转场面板与信号色 |
| Yami | 蓝灰三级表面（`#13141A` / `#1D1F26` / `#272A33`）+ 蓝色强调 `#284CB8` | 直接的 token 映射：`window` / `surface` / `raised` / `accent` |
| Daylight | 浅底 `#EEF1F5`、深字 `#1B2430`、深橙强调 `#C2410C` | 按同样信息层级设计的浅色高对比主题 |

三套主题共享同一份 QSS 模板和同一组 47 个 token；预览橙、节目绿、录制红作为**功能信号色**在每套主题里都保留（Daylight 使用同色相略深的变体以满足白底对比度）。

### 调音台

- 竖向条、可横向滚动；条内自上而下为编号、名称、dB 数值、峰值表、推子、`M`/`S`
- 主通道单独一条：主推子、`M` 与带 0 / -6 / -12 / -24 / -48 dB 刻度的主表
- 主表分段语义：正常绿、预警黄、削波红（`#37D247` / `#E5AF24` / `#C01C37`）
- 0.9 起每条通道条底部带 48 px 实时峰值表；主表与通道表共用 150 ms 峰值保持 + 6 dB/tick 回落

### 设置

设置界面采用左侧分类导航 + 右侧分页；主题卡片与即时预览：选择主题即可看到效果，取消恢复原主题。0.4 的六页（常规 / 视频 / 音频 / 输出 / 快捷键 / 关于）在 0.7 扩展为 16 页。

## 中文术语

Mixvera 的中文术语采用现场导播的通行说法：

| 英文 | 本项目 |
| --- | --- |
| Cut | 硬切 |
| Fade | 淡入淡出 |
| Wipe | 划像 |
| Slide | 滑动 |
| Zoom | 缩放 |
| Record | 录制 |
| Stream | 推流 |
| Preview | 预览 |
| Program | 节目 |
| Audio Mixer | 调音台 |

「硬切」强调 Cut 的无过渡特性；「调音台」是现场制作里比「音频混合器」更常用的叫法。英文界面保留 `CUT` / `AUTO` / `FTB` / `T-BAR` 缩写。

## 0.5：叠加层与标题

| 界面元素 | 落点 |
| --- | --- |
| 页脚叠加层行（OVERLAY 1–4，点击开关 / 右键选输入） | `main_window.cpp` 页脚、`OverlayLayer` |
| 预览叠加复选框 | 页脚 `PVW OVL`（`previewOverlaysToggle`） |
| 输入条右键「叠加层」子菜单 | `input_panel.cpp` `showContextMenu` |
| Fly / Cube 转场按钮（2×3 网格） | `transition_bar.cpp`、`compositor.cpp` `mix()` |
| 标题四样式：全屏 / 下三分之一 / 倒计时 / 比分牌 | `source_providers.cpp` `TitleProvider`、`add_input_dialog.cpp` |
| 标题控制子菜单（倒计时开始/暂停/重置、比分 ±1） | `input_panel.cpp`、`main_window.cpp` `onTitleAction` |
| 快照按钮与 `Ctrl+Shift+P` | `main_window.cpp` `onSnapshot` |

## 0.6：竖屏、抠像与字幕

| 界面元素 | 落点 |
| --- | --- |
| 竖屏 / 横屏画布 | 画布预设（1080×1920 / 720×1280 / 1080×1080）、「视图 → 横屏 / 竖屏模式」、`--canvas` |
| 蓝 / 绿幕抠像 | 输入属性「CHROMA KEY」：绿幕 / 蓝幕 / 自定义色 |
| 抠像参数分组 | `chromaColor` / `chromaSimilarity` / `chromaSmoothness` / `chromaSpill`；键色 + 容差 + 边缘 + 溢色四段 |
| 字幕条 / 滚动字幕 | 多行预置文案 + 输入条右键逐句切换；滚动速度 20–800 px/s |

抠像保持整幅键控，不做区域限定与异形遮罩；字幕不做在线服务。

## 0.6（续）：标题包装与显示模式

### 标题包装

添加输入 → 标题 → 「标题包装」行（路径 + `Browse…` + `Elements…`）；包装信息标签显示可编辑元素数量；包装样式下「字幕文案」多行框用作逐句文本。输入条右键提供「保存标题预置…」「上一个 / 下一个标题预置」「删除标题预置」「设置标题文字…」「上一句字幕 / 下一句字幕 / 清除标题文字」。

包装文档支持 `.gtzip`（zip 内 `document.xml` + `resources.xml`）、散装 `.xaml` 与未压缩目录；元素、画笔、Storyboard、Ticker、时钟与 QR 语义按文档内容渲染。仓库不分发任何第三方模板。

### 显示模式

| 界面元素 | 落点 |
| --- | --- |
| 设置 → 视频「显示模式」下拉 | `settings_dialog.cpp` 的 `canvasMode` |
| 视图菜单互斥的横屏 / 竖屏 | `main_window.cpp` 的 `landscapeAction` / `portraitAction` |
| `--mode landscape\|portrait` | `apps/mixvera/main.cpp` |

## 有意不做的事

- 不复制任何第三方软件的图标、QSS 全文、位图资源或语言包文本
- 不实现依赖厂商 SDK 或在线服务的能力：DeckLink 采集卡、PTZ、Telestrator、Stinger 视频、在线标题与 AI 语音字幕
- 不实现虚拟摄像头、场景集合（Scene Collection）等本版范围外能力
- 标题包装只读渲染；仓库附带的演示包装是自绘的

## 0.7：工作区与 Input Select

| 界面 | 落点 | 说明 |
| --- | --- | --- |
| 44 px 顶栏 | `main_window.cpp` | 预设快捷按钮、工程名、场景 / 调音台开关、设置 / 全屏、REC / STREAM |
| 164 px 转场列 | `TransitionBar` | 快速播放、硬切、自动、Fade / Merge / Wipe / CubeZoom、Zoom / Fly、FTB、槽 1–4、横向 T-Bar、MIX 与时长 |
| 208×190 输入卡片 | `InputTile` | 两行按钮；叠加层按钮按工程点亮，循环 / 静音写回参数 |
| 58 px 页脚 | `main_window.cpp` | 添加输入 / 录制 / 外部输出 / 推流 / 多路录制 / 播放列表 / 叠加 / 快照，右侧叠加层 1–4 与预览叠加 |
| Input Select 左侧 184 px 列表 | `AddInputDialog` | 0.8 起 21 项全部可创建 |
| 视频页 Recent files、Alpha、Interlaced、Count、Clear | Input Select 视频页 | 最近 12 条、Alpha / 隔行参数、批量 1–99、清除 |
| 详情页签 Chroma Key / Input Effects | Input Select | 不支持的输入禁用抠像页并自动切到输入效果 |
| 设置 16 分类 | `SettingsDialog` 导航 | 显示 / 输出 / I / SRT / 选项 / 性能 / 解码器 / 录制 / 外部输出 / 音频 / 音频输出 / 网络控制器 / Tally 灯 / 快捷键 / 触发器 / 脚本 / 警报 / 关于 |
| 添加输入 Photos / Image Sequence / Video Playlist / Video Delay | 添加输入类型列表 | 参数按常用项精简 |
| INPUT EFFECTS 面板 | Input Select | 位置、裁剪、边框、调色；场景项布局保持独立 |
| 页脚 PlayList / Output 菜单 / `PlaylistDialog` | 播放列表 | 每项时长与转场、循环 / 手动 / 清叠加 |
| 设置 → 输出 / `RecordingInfoDialog` | 录制 | 容器、码率、容错 MP4；状态与文件信息 |
| External Output / 设置 → 输出 | 第二屏 | 无边框全屏、置顶、隐藏光标 |
| View → MultiView | 多画面 | 单窗口固定布局 |
| `OverlaySettingsDialog` | 叠加设置 | 4 层逐层全屏 / PIP、几何、透明度、变换、边框、自动隐藏 |
| 文件菜单 / 设置存储 | 预设 | 最近 10 个、上次预设、预设文件夹、脏标记、关闭确认、缺失媒体定位 |
| 设置 → 快捷键 | 快捷键 | 表格编辑、按键查找、恢复默认、冲突检测 |

### 主工作区与 Input Select

- **主工作区**：窗口从上到下为 44 px 顶栏、164 px 转场列、246 px 输入条与 58 px 页脚。输入卡片固定 208×190，预览橙色、节目绿色描边；卡片按钮分两行，叠加层 1–4 按工程状态点亮，循环与静音直接写回输入参数。
- **转场列**：快速播放、硬切、自动、Fade / Merge / Wipe / CubeZoom、Zoom / Fly、FTB、转场槽 1–4、横向 T-Bar 与时长同列排布；AUTO 完成后交换 PGM / PVW，进度回到 0。
- **Input Select**：左侧 184 px 类目列表按功能顺序排列 Video、Camera、Screen、Window、Image、Photos、Image Sequence、Video Playlist、Video Delay、Title、Colour、Test Pattern，以及 DVD、NDI、Stream / SRT、Instant Replay、PowerPoint、Virtual Set、Web Browser、Video Call、Zoom。0.8 起全部 21 项可创建，按输入种类切换到对应详情页；支持抠像的输入启用 Chroma Key 页，其余自动切到 Input Effects。视频页支持最近 12 条、Alpha、Interlaced、Count（1–99）与 Clear，批量添加时逐份生成唯一 id 与不重复名称。
- **设置**：左侧分类导航 16 页，每页页脚提供导入 / 导出、恢复默认与高级设置。
- **AUTO 闪回**：转场 tick 先推进 AUTO 进度并在到达 100% 时完成 `take()`，再采样与渲染 PGM / PVW；否则完成帧仍按旧节目渲染，下一帧才切换，形成一帧旧画面闪回。回归测试在 AUTO 后每约 2 ms 采样一次节目画面，断言首个新节目帧之后不再出现旧帧。

## 0.8：补齐的输入页、设置页与控制界面

| 界面 | 内容 |
| --- | --- |
| Input Select → DVD | 光盘镜像 / VIDEO_TS 路径、循环；提示跳过 DVD 菜单 |
| Input Select → NDI | 可编辑源下拉、刷新；运行时缺失时显示占位说明 |
| Input Select → 流 / SRT | URL、解码帧率、断线重连；URL 必填 |
| Input Select → 即时回放 | 回放窗口 1–30 秒、速度 10–400%、循环；提示双击 / Reset 取新片段 |
| Input Select → PowerPoint | 演示文稿路径、幻灯片间隔、循环；COM 导出提示 |
| Input Select → 虚拟演播室 | 摄像头、背景图、主持人尺寸；抠像颜色沿用 Chroma Key 页 |
| Input Select → 网页浏览器 / 视频通话 / Zoom | 地址、窗口宽高；占位提示按类别切换为普通网址 / 会议链接 / Zoom Web 加入链接 |
| 设置 → 选项 | 输入默认 Alpha / 隔行、自动加入场景、自动送入预览；PlayList 与 MultiCorder 说明 |
| 设置 → 性能 | 预览刷新（跟随项目帧率或 1–60 fps）、缩略图帧率（1–30 fps）；节目输出不受限 |
| 设置 → 解码器 | 硬件加速下拉与 ffmpeg / NDI 运行库状态；缺失 ffmpeg 时提示受影响输入 |
| 设置 → 音频输出 | 电平输入设备、监听输出设备、监听开关与音量；默认设备选项；PROGRAMME BUS 卡片（主增益滑杆、主静音、是否写入录制与推流） |
| 设置 → 网络控制器 | 开关、端口、LAN、Token 生成；显示远程 URL 与 API 列表 |
| 设置 → Tally 灯 | 开关、UDP / TCP / 串口、主机 / 端口 / 波特率、发送测试；协议为换行文本 |
| 设置 → 触发器 | 规则表：启用、事件、触发输入、动作、目标输入、层；添加 / 删除 |
| 设置 → 脚本 | 等宽 JavaScript 编辑器、运行脚本、重置示例与 API 摘要 |
| 设置 → 警报 | 文字、时长、叠加层、颜色、显示测试警报 |
| 页脚 → 多路录制 | 输入勾选列表、全选 / 全不选、输出文件夹、开始 / 停止与状态 |

- 设置对话框底部固定显示当前版本；页脚导入 / 导出 / 默认值对所有页有效，`确定` 后主窗口立即应用。
- Web 遥控页与桌面主题一致：顶部 PROGRAM / PREVIEW / REC / STREAM，中部 CUT / AUTO / SNAPSHOT / REC / STREAM，输入按钮左键切节目、右键切预览，底部警报输入。
- 新增截图：`docs/demo/mixvera-0.8-workspace-zh.png`、`mixvera-0.8-input-stream-zh.png`、`mixvera-0.8-input-browser-zh.png`、`mixvera-0.8-settings-web-zh.png`、`mixvera-0.8-settings-tally-zh.png`、`mixvera-0.8-settings-activators-zh.png`、`mixvera-0.8-settings-scripting-zh.png`。

## 0.9：混音总线

| 界面 | 内容 |
| --- | --- |
| 调音台通道条 | 名称下方 48 px 峰值表，弹道与主表一致；推子双击回 0 dB |
| 调音台 MASTER 条 | 主推子（-60…+12 dB）、`M` 静音、带刻度的主表与 dB 读数 |
| 设置 → 音频输出 → PROGRAMME BUS | 主增益滑杆与实时 dB 读数、主静音、`Include the mix in recordings and streams` 开关 |
| 调音台底部提示 | 「Programme mix: every audible input is summed and recorded with the video.」 |

新增截图：`docs/demo/mixvera-0.9-mixer-zh.png`、`mixvera-0.9-settings-audio-zh.png`。

## 0.9.1：六总线、Stinger 与四个新对话框

| 界面 | 内容 |
| --- | --- |
| 转场列 → Stinger | `Stinger` 类型按钮；选中后展开「Choose Clip…」、`Cut at`（毫秒，0 表示片段中点）、`Audio`（Mute / Play clip audio）；未选片段时按钮提示「No clip selected」 |
| 调音台通道条 → DSP | 名称下方的 `DSP` 按钮，处理链启用时保持点亮；打开该通道的 DSP 编辑器 |
| 调音台通道条 → 路由 | `PGM` + `1`–`5` 六个小按钮，对应 `mixerMask` 六位；按下的位决定送哪几条总线 |
| 调音台 AUX 发送机架 | 主条右侧五列 `AUX 1`–`AUX 5`，每列发送电平、`M` 静音与峰值表；提示「PGM is the master bus. AUX 1–5 carry the inputs routed to them, post-fader and before the master fader.」 |
| 设置 → PTZ | 「PTZ 控制」卡片（未配置摄像机时的说明与「打开 PTZ 控制…」按钮）与「预置位」卡片 |
| 设置 → 数据源 | 「命名值」卡片（列表为空时的说明与「编辑数据源…」按钮）与绑定 / 过期说明 |
| 设置 → 音频 DSP | 「输入处理链」「噪声门与压缩器」「总线」「录制来源」四张卡片 |
| 设置 → 推流目标 | 「目标」卡片（列表为空时的说明与「编辑推流目标…」按钮）与「协议 × 编码」说明 |
| 工具菜单 | `PTZ 控制…`（`Ctrl+Alt+P`）、`标注`（可勾选，`Ctrl+Alt+T`）、`清除标注` |
| PTZ 控制对话框 | 8 向盘 + 变焦 / 对焦摇杆 + 6 个预置位 + 状态行 |
| 数据源对话框 | 名称、类型（字面量 / 文件 / HTTP）、来源、间隔、启用；状态行显示最后错误或「已过期」 |
| 推流目标对话框 | 目标表（启用、名称、URL、分辨率、帧率、码率、编码、总线）与逐目标编辑区 |
| 标题元素对话框 → 特效 | 类型（Shadow / Glow / Blur / Skew / Flip X / Flip Y）、数量、颜色、偏移、角度 |
| 添加输入 → 抠像 → 区域 | 范围下拉（整幅 / 矩形 / 多边形）、矩形 X / Y / W / H 百分比、多边形点列 |

新增截图（中英各一份）：

- `mixvera-0.9-mixer-zh.png` / `-en.png`（工作区 + 调音台，含 Stinger 按钮、DSP 与 AUX 机架）
- `mixvera-0.9.1-settings-dsp-zh.png` / `-en.png`（音频 DSP 页）
- `mixvera-0.9.1-settings-ptz-zh.png` / `-en.png`（PTZ 页）
- `mixvera-0.9.1-settings-data-zh.png` / `-en.png`（数据源页）
- `mixvera-0.9.1-settings-stream-zh.png` / `-en.png`（推流目标页）
- `mixvera-0.9.1-daylight-zh.png` / `-en.png`（Daylight 主题下的 0.9.1 工作区）
- `mixvera-demo-zh.png` / `-en.png`（默认工程整窗）

## 复现截图

界面状态可以完全用命令行复现：

```powershell
.\build\mingw\Mixvera.exe --no-restore --lang zh_CN --theme charcoal --show-mixer --screenshot docs\demo\shot.png --screenshot-delay 2800
.\build\mingw\Mixvera.exe --no-restore --lang zh_CN --settings-screenshot docs\demo\settings.png --settings-page 1
.\build\mingw\Mixvera.exe --no-restore --lang zh_CN --add-input-screenshot docs\demo\add-input.png --add-input-category 0
```
