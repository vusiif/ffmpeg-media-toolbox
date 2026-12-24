# FFmpeg Media Toolbox 全量代码审查报告

- **项目版本**：`ffmedia-toolbox` `v1.0.0`（基线提交 `bb023a3`）
- **审查日期**：2026-12-24
- **审查方式**：Swarm 5 路 `Gemini Helium (High)` 并行全量静态审查 + 协调员对关键 P0/P1 问题逐行源码复核
- **覆盖范围**：`src/` 全部 145 个 `.h/.cpp`、`tests/` 全部 25 个 `tst_*.cpp`、`i18n/ffmedia_en.ts` 与 `ffmedia_zh_CN.ts`（789 条翻译键）、`CMakeLists.txt`、`CMakePresets.json`、`ElaWidgetTools/`、`README.md`、`AGENTS.md` 与 `docs/ffmpeg-media-toolbox-review.md`
- **核验边界说明**：当前仓库无预建构建目录（`cmake-build-*` / `build/` / `out/` 均不存在），且本次审查严格保持只读、不改动代码与不产生构建产物，因此**未实际执行编译与 `ctest`**；所有发现均基于磁盘真实源码、配置与静态脚本分析逐行查验。

---

## 1. 全局审查摘要

### 1.1 问题严重级别统计（跨模块去重后）

| 级别 | 定义 | 独立项数 | 核心集中领域 |
| --- | --- | ---: | --- |
| **P0** | 阻断构建、必现崩溃或默认路径必败 | **3** | 跨区域 MSVC `/showIncludes`、质量评估滤镜图多指标复接、空指针解引用 `m_locator` |
| **P1** | 核心功能错误、数据覆盖/泄露、安全注入/路径穿越、并发竞态、干净克隆测试必败 | **29** | FFmpeg 命令/滤镜构造、两遍编码并发竞态、队列重入与持久化阻塞、批处理路径穿越与循环监控、弹窗异步/临时文件泄漏、语言切换与测试隔离 |
| **P2** | 状态不同步、UI 主线程阻塞、边界逻辑缺陷、硬编码 UI 文案与 `retranslateUi()` 缺口 | **36** | 5 处 `QProcess::waitForStarted()` 及页面同步探针、i18n 48 处中文硬编码与 6/8 弹窗翻译遗漏、构建打包与测试健壮性 |
| **P3** | 框架风格统一、代码重构、死代码与 62 个孤儿翻译键、文档漂移 | **17** | 1009 行 `FFmpegCommandBuilder` 拆分、62 个可清理 `.ts` 键、`README.md`/`AGENTS.md` 与代码同步 |

### 1.2 总体工程评价

`ffmedia-toolbox` 在 v1.0.0 阶段已完成极高密度的功能扩展（从基础转码演进至包含 SmartCut、VMAF/SSIM/PSNR 评估、滤镜工作室、字幕/Whisper、多轨画中画、GIF/WebP/APNG 动图、音频标签批量编辑、批处理流水线与目录监听在内的全功能工作台），且在安全基线（全面采用 `QProcess` 参数数组零 shell 注入、CutExport 暂存区与原子发布、`QSaveFile` 队列持久化、全仓零 `tr()`/`qtTrId()` 误用）上已有良好根基。

当前最主要的工程债集中在三类：
1. **FFmpeg 滤镜图与参数语义缺陷**：部分高频功能（多指标质量评估、硬字幕烧录、`-ss` + `-to` 裁剪、HDR 色调映射、静默视频画中画混音、滤镜路径单引号转义）在真实媒体文件上会直接失败或产出错误时长/画质。
2. **并发调度与主线程阻塞**：`ConvertPage` 两遍编码拆分独立 Job 并发竞态、`FFmpegLocator::autoDetectAsync()` 跨线程解引用 `QPointer`、`JobQueue` 重入递归与全量同步落盘、以及后端 5 处 `waitForStarted()` + UI 页面多处同步 `probe()` / `waitForFinished()`。
3. **跨环境构建、测试隔离与 i18n 闭环**：英文 MSVC 构建坏损、干净克隆下 `tst_UntruncProcess` 必败、测试污染宿主注册表、以及运行时语言切换无法刷新已打开弹窗且不持久化。

---

## 2. P0 阻断与必败问题（需最优先修复）

| 编号 | 模块 | 精确位置 | 根因与影响 | 修复建议 |
| --- | --- | --- | --- | --- |
| **P0-1** | CMake / 构建系统 | `CMakeLists.txt:18-23` | 无条件硬编码 `CMAKE_CXX_CL_SHOWINCLUDES_PREFIX` 和 `CMAKE_CL_SHOWINCLUDES_PREFIX` 为 `"注意: 包含文件:  "`。在英文 MSVC（含 GitHub Actions `windows-latest`）下 `cl.exe` 输出 `"Note: including file: "`，导致 Ninja 逐字节解析 `/showIncludes` 失败，静默破坏头文件增量依赖追踪并向 stdout 倾倒海量原始包含日志。 | 移除无条件覆盖，交由 CMake 自动探测；仅在明确检测到中文区域且 CMake 自动探测失败时才做兜底。 |
| **P0-2** | 质量评估引擎 | `src/quality/VideoQualityEvaluator.cpp:180-217`（调用方 `VideoQualityDialog.cpp:277`、`ABCompareDialog.cpp:293`） | `VideoQualityOptions` 默认同时开启 `calculateVmaf`、`calculateSsim`、`calculatePsnr` 为 `true`，但 `buildCommand()` 在多个滤镜间直接复用同一个 `[dist]` 与 `[0:v]` 输出焊盘而未插入 `split`。FFmpeg 会直接报错 `Output pad ... is already connected`，导致默认多指标评估必败。 | 统计启用指标数 `N`；当 `N > 1` 时生成 `[0:v]split=N[r0][r1]...` 与 `[dist]split=N[d0][d1]...` 分别馈入各指标滤镜，并补充 `-an` 与 `setpts=PTS-STARTPTS`。 |
| **P0-3** | 损坏扫描 / 质量评估 / 弹窗 | `src/media/CorruptedVideoScanner.cpp:365`、`src/quality/VideoQualityEvaluator.cpp:245`、`src/app/dialogs/SubtitleStudioDialog.cpp:582,621`、`src/app/dialogs/FilterStudioDialog.cpp:738-739` | 调用 `m_locator->ffmpegPath()` 或 `m_queue->addJob(job)` 前未校验空指针及 `m_locator->isValid()`（对比 `MediaSalvageEngine.cpp:44` 与 `LosslessCutDialog.cpp:689` 均有保护），传入空指针或未初始化定位器直接解引用崩溃。 | 统一在入口增加 `if (!m_locator || !m_locator->isValid())` 及 `if (!m_queue)` 守卫，发射错误信号或弹出提示并安全返回。 |

---

## 3. P1 高危问题清单（按子系统归类）

### 3.1 核心执行层、任务队列与批处理（`core-exec`）

1. **`buildSubtitleBurnin()` 向单输入 `subtitles` 滤镜传入双输入焊盘 `[0:v][1:s]`（硬字幕必败）**
   - 位置：`src/ffmpeg/FFmpegCommandBuilder.cpp:768-785`（调用方 `src/app/pages/video/VideoEffectsTab.cpp:374`）
   - 根因：冗余添加 `-i subtitlePath` 并构造 `[0:v][1:s]subtitles=filename=<path>[v]`，而 FFmpeg `subtitles` 滤镜仅接受单一视频输入焊盘。
   - 修复：移除第二个 `-i subtitlePath`，改为 `[0:v]subtitles=filename=<escaped>[v]`。

2. **`buildTrim()` 与 `buildGif()` 混用输入侧 `-ss` 与输出侧 `-to` 导致结束时间严重错位**
   - 位置：`src/ffmpeg/FFmpegCommandBuilder.cpp:414-436, 587-612`
   - 根因：`-ss startSec` 置于 `-i` 之前会将时间戳归零，后续 `-to endSec` 被当作“持续时长 `endSec` 秒”而非绝对时间戳（例如裁剪 `60s`–`70s` 实际产出 `60s`–`130s` 共 70 秒）。（对比 `BatchPipeline.cpp:131-134` 已正确使用 `-t (endSec - startSec)`。）
   - 修复：当 `startSec > 0` 时改为计算 `duration = endSec - startSec` 并输出 `-t`，或在精确重编模式将 `-ss` 后置。

3. **`escapeFilterPath()` 单引号转义失效（路径破坏与滤镜图注入风险）**
   - 位置：`src/ffmpeg/FFmpegCommandBuilder.cpp:931-940`（同类问题见 `src/filters/MediaFilterStudio.cpp:159-165` 的 `lut3d` 路径）
   - 根因：单引号包裹 `'...'` 内将 `'` 替换为 `\'`。在 FFmpeg `av_get_token` 规则中，单引号内部反斜杠**不转义**单引号，导致引号提前闭合；路径含撇号（如 `O'Brien\sub.srt`）立即报错，恶意文件名可通过 `',movie=...` 注入额外滤镜节点。
   - 修复：按 FFmpeg `av_get_token` 规范转义单引号（关闭引号、转义单引号、重开引号 `'\''` 并在多层级滤镜解析下做单元测试覆盖 `'`、`:`、`[`、`]`、`,`、`;`）。

4. **HDR 转 SDR 仅输出裸 `tonemap=<algo>` 缺少线性光与色彩空间转换链**
   - 位置：`src/ffmpeg/FFmpegCommandBuilder.cpp:150-153`（联动 `src/app/pages/convert/ConvertAdvancedCard.cpp:207-212`）
   - 根因：直接拼接 `tonemap=<algo>` 而未做 `zscale=t=linear:npl=100,format=gbrpf32le,zscale=p=bt709` 线性化与输出 `zscale=t=bt709:m=bt709:r=tv,format=yuv420p` 转换，且 `options.hdrTonemap` 未做白名单校验。
   - 修复：白名单校验 `{hable, mobius, reinhard, clip, linear, gamma, none}` 并构建完整线性化 `zscale` + `tonemap` 链（提前检查 `FFmpegCapabilities::hasFilter("zscale")`）。

5. **`FFmpegLocator::autoDetectAsync()` 在工作线程解引用非线程安全的 `QPointer`，且失败时 `waitForDetection()` 死等 10 秒**
   - 位置：`src/ffmpeg/FFmpegLocator.cpp:29-74`
   - 根因：`QtConcurrent::run` 捕获 `QPointer<FFmpegLocator> self` 并在后台线程直接调用 `self->probe(...)` 等成员方法（`QPointer` 非线程安全，退出析构时存在 UAF/数据竞争）；若本地未安装 FFmpeg，`pathsChanged()` 永不触发，导致 `waitForDetection(10000)` 必卡满 10 秒。
   - 修复：将探测辅助函数改为接收值拷贝参数的 `static` 方法，结果通过 `QMetaObject::invokeMethod` 回到 GUI 线程，并无条件发射独立的 `detectionFinished(bool)` 信号。

6. **`JobQueue` 同步启动失败引发 `startNext()` ↔ `onJobFinished()` 互递归，且 `cancelAll()` / `retryAllFailed()` 循环中提前触发调度**
   - 位置：`src/jobs/JobQueue.cpp:195-217, 323-341, 452, 473-580`、`src/ffmpeg/FFmpegProcess.cpp:77-82`
   - 根因：`startJob()` 内同步 `waitForStarted(2000)` 失败直接同步触发 `onJobFinished()` → `startNext()`，大队列遇损坏二进制会深度递归并提前触发 `allJobsFinished()`；`cancelAll()` 逐项调用 `cancelJob()`，每次取消都会在循环未结束时调用 `startNext()` 把后续 `Pending` 任务依次拉起再杀掉；`retryAllFailed()` 同理破坏优先级顺序。
   - 修复：为 `startNext()` 引入重入保护或 `Qt::QueuedConnection` 异步派发；`cancelAll()` / `retryAllFailed()` 先批量更新状态再统一落盘并触发一次 `startNext()`。

7. **两遍编码（2-Pass）以两个独立 Job 入队：多并发下竞态失败且永久泄漏 pass 日志**
   - 位置：`src/app/pages/ConvertPage.cpp:312-331`、`src/ffmpeg/FFmpegCommandBuilder.cpp:253-270`
   - 根因：未复用 `Job::setCommandSequence()`，而是分别 `addJob(job1)` 与 `addJob(job2)`。当并发数 `>= 2` 时 Pass 2 与 Pass 1 同时启动直接失败；即使并发为 1，Pass 1 失败后 Pass 2 仍会继续执行；`%TEMP%/ff_pass_*` 文件永不清理。
   - 修复：改为单任务 `Job::setCommandSequence()` + 独立 `QTemporaryDir` 工作区，确保串行依赖与完成后自动清理。

8. **`JobQueue` 持久化在 GUI 线程全量同步重写 10,000 行进度日志，`clearCompleted()` 退化为 $O(N^2)$**
   - 位置：`src/jobs/Job.cpp:126-132, 198-205`、`src/jobs/JobListModel.cpp:200-208`、`src/jobs/JobQueue.cpp:62-64, 113, 173, 339, 361-365, 444-446`
   - 根因：每秒约 24 条 `-progress pipe:1` 行全部灌入 `m_logs`（上限 10,000）并完整序列化进 `jobs.json`；每次状态变更与 `rowsRemoved` 都同步写盘，清理 200 条任务触发 201 次完整 JSON 序列化与磁盘写入。
   - 修复：将进度键值对与诊断日志分离（持久化仅保留最近 200 行关键错误/摘要）；`savePersistence()` 使用 `QTimer(250ms)` 防抖并在析构中刷盘；`clearCompleted()` 改为批量移除。

9. **`BatchPipeline` 在启用 `hwAccel` 时静默把 `"copy"` 替换为 `h264_nvenc` 有损重编码**
   - 位置：`src/pipeline/BatchPipeline.cpp:191-196`、`src/ffmpeg/FFmpegCapabilities.cpp:210-224`
   - 根因：未过滤 `vc == "copy"` 即调用 `caps->bestHwEncoder("copy")`，而 `bestHwEncoder()` 未命中 265/av1 后直接默认回落到 H.264 硬编器。
   - 修复：`BatchPipeline` 跳过 `vc == "copy"`，且 `bestHwEncoder()` 仅对明确的 H.264/HEVC/AV1 输入返回硬编器，未知值返回空串。

10. **批处理平铺输出同名碰撞覆盖数据（TOCTOU 竞态 + `-y` 强制覆盖）**
    - 位置：`src/output/OutputNaming.cpp:57-80`、`src/app/pages/BatchPage.cpp:314, 341`
    - 根因：`ensureUniquePath()` 仅检查磁盘当前是否存在文件。同秒批量入队不同子目录下的同名文件（如 `dirA/clip.mp4`、`dirB/clip.mp4`）且不保留目录树时，获得完全相同的目标路径，配合 `-y` 后写覆盖前写（或并发写锁冲突）。
    - 修复：批量入队时传入 `QSet<QString> reservedPaths` 预留已分配路径；9,999 次上限耗尽时附加短 UUID 而非返回已存在路径。

11. **`BatchExportMatrix::sanitizeSubPath()` / `resolveOutputPath()` 存在目录穿越漏洞**
    - 位置：`src/batch/BatchExportMatrix.cpp:113-124, 176-194`
    - 根因：仅统一斜杠并去除首尾 `/`，未过滤 `..` 段、盘符（`C:/...`）及 `inputBaseName`/`suffix`/`extension` 中的非法路径字符，`QDir().mkpath(targetDir)` 可在输出根目录之外创建目录并写入文件。
    - 修复：拆段过滤 `.`、`..`、空段与含 `:` 盘符段，并用 `QDir(base).relativeFilePath(QDir::cleanPath(target))` 断言结果不以 `..` 开头且非绝对路径。

12. **`FolderWatcherService` 未拦截 `outputPath` 位于 `watchPath` 内的无限转码死循环**
    - 位置：`src/batch/FolderWatcherService.cpp:58-92, 134-164`
    - 根因：`m_outputPath` 保存后从未被读取校验。当输出目录与监控目录相同或在其子目录下时，每次转码产物都被当作新输入反复触发转码直至占满磁盘。
    - 修复：在 `startWatching()` 校验规范化路径重叠并拒绝/告警，扫描时跳过位于 `m_outputPath` 下的文件。

---

### 3.2 媒体探测、修复、剪辑、滤镜、字幕、合成器、动图与音频引擎（`media-engines`）

13. **`UntruncProcess` 误判旧文件或同名通配文件为本次修复成功**
    - 位置：`src/repair/UntruncProcess.cpp:104-127, 196-204`
    - 根因：`predictFixedPath()` 未核验文件是否在本轮执行中创建/更新，且使用未转义的通配符 `completeBaseName() + "*_fixed*"`；即使进程非零退出，只要匹配到任意非空旧文件即上报 `finished(true, ...)`。
    - 修复：启动前记录目标目录快照/时间戳或隔离输出，转义通配特殊字符，仅对本轮新生成/更新的有效文件上报成功。

14. **`MediaSalvageEngine` 非零退出误报成功、无条件 `-y` 覆盖、对非 MP4/MOV 容器误传 `-movflags +faststart`**
    - 位置：`src/repair/MediaSalvageEngine.cpp:139, 148-157, 167-177, 232-255`
    - 根因：始终传 `-y`；进程非零退出时只要输出文件非空即判 `State::Success`；对 `.mkv`/`.avi`/`.ts`/`.webm` 也传递 `-movflags +faststart`；`ForceTranscode` 缺少 `-pix_fmt yuv420p` 与偶数分辨率保证。
    - 修复：使用临时文件暂存并核验退出码/mtime；仅当后缀为 `mp4`/`mov`/`m4v` 时加 `-movflags +faststart`；`libx264` 补充 `-pix_fmt yuv420p` 与偶数缩放。

15. **`AnimatedImageEngine` `-t` 截断 `PingPong` 反向段、WebP/APNG 循环参数非法与 `reverse` OOM 风险**
    - 位置：`src/animation/AnimatedImageEngine.cpp:112-115, 124-169, 178-199, 212-222`
    - 根因：`-t` 置于 `-i` 之后限制输出时长，使时长翻倍的 `PingPong` 整个倒放后半段被砍掉；`loopCount == -1`（播放一次）会向 APNG/WebP 输出非法参数 `-plays -1` / `-loop -1`（应为 `1`）；长片段 `reverse`/`PingPong` 将全部未压缩帧缓存至内存。
    - 修复：将 `-t` 移至 `-i` 之前；对 WebP/APNG 将 `loopCount == -1` 映射为 `1`；为带标签滤镜图显式 `-map [outv]`；增加 `reverse`/`PingPong` 时长与帧数护栏。

16. **`MultiTrackCompositor` 静音输入必败、`borderColor` 滤镜注入、伪闪避（Ducking）与 `hstack`/`vstack` SAR 失效**
    - 位置：`src/compositor/MultiTrackCompositor.cpp:82-104, 124-149, 186-197`（联动 `PipCompositorDialog.cpp:799`）
    - 根因：默认 `MixDual` 与 `Ducking` 硬编码 `[0:a]`/`[1:a]` 混音，任一视频无音轨即报错 `Stream specifier ':a' matches no streams`；`borderColor` 未校验直接拼入 `drawbox` 可注入滤镜语法；`Ducking` 仅静态乘以 `0.25` 音量而非 `sidechaincompress`；`SideBySide`/`TopBottom` 缺少 `setsar=1`；`scale2ref` 在 FFmpeg 7+ 已弃用。
    - 修复：根据探针结果动态降级音轨映射（或注入 `anullsrc`）；正则校验 `borderColor`；实现真正 `sidechaincompress` 或更名提示；补充 `setsar=1`、`format=yuv420p` 与偶数宽高约束。

17. **`AudioTagEngine` 封面嵌入破坏 WAV/AAC/OGG/OPUS，且封面提取命令误拷主视频流**
    - 位置：`src/audio/AudioTagEngine.cpp:193-204, 221-225, 253-255, 265-275`
    - 根因：`buildExtractCommand()` 对所有格式无条件追加 `-i cover -map 1:0 -c:v copy`，但 raw ADTS `.aac`、`.wav`、Ogg/Opus 不支持附加视频流；`buildCoverExtractCommand()` 仅用 `-an -vcodec copy`，对含视频轨的 MP4/MKV 会拷出整段主视频而非封面图。
    - 修复：仅对 `MP3`/`M4A`/`FLAC` 启用封面流映射；封面提取改用 `-map 0:v:m:disposition:attached_pic -frames:v 1`。

18. **`SubtitleEngine` UTF-8 BOM 丢弃第 1 条字幕、`serializeAss()` 注入风险与 `saveToFile()` 忽略写失败**
    - 位置：`src/subtitles/SubtitleEngine.cpp:81, 135, 199-214, 259-299, 314-334`
    - 根因：`QString::trimmed()` 不移除 `U+FEFF` BOM，Windows 常见带 BOM 的 `.srt` 首条编号 `"\uFEFF1"` 解析失败导致第一句字幕静默丢失；`serializeAss()` 未转义正文的 `{`/`}` 覆盖标签、未剥离标题换行符；`saveToFile()` 未检查 `file.write()` 返回值与 `file.error()`。
    - 修复：入口统一剥离 `U+FEFF`；转义 ASS 特殊符号并清洗标题控制字符；完整校验写入字节数与 `flush()`/`error()`。

19. **`CutExportBuilder` & `SmartCutEngine` 拼接参数失配、5.1 声道 `adelay` 错位、VP9 缺 `-b:v 0` 与 `ffconcat` 换行注入**
    - 位置：`src/cut/CutExportBuilder.cpp:69-90, 101-118, 146-184`、`src/cut/SmartCutEngine.cpp:117-146, 159-230, 259-269`
    - 根因：（a）重编头尾与直拷主体拼接未对齐 SPS/PPS/profile/level/timebase，且未限制源容器类型即对 `.ts` 等 Annex-B 流加 `-bsf:v h264_mp4toannexb`；（b）`adelay=%1|%1` 仅延迟前两声道（同类问题见 `VideoAudioTab.cpp:241-244`）；（c）`libvpx-vp9` 未加 `-b:v 0` 落入低码率上限模式；（d）`planSmartCut` 容差 `1e-6s` 细于 CLI 毫秒精度，产生 `-t 00:00:00.000`；（e）`generateConcatFileList()` 未拦截 `\r`/`\n`，配合 `-safe 0` 存在 `ffconcat` 指令注入。
    - 修复：改用 `adelay=%1:all=1`；VP9 加 `-b:v 0`；限定 AVCC 容器才用 `h264_mp4toannexb`；对齐容差 `>= 1ms` 并剔除亚帧碎片；拒绝或清洗路径中的 `\r`/`\n`。

20. **`MediaProbeService` 将带封面的纯音频误判为 `MediaType::Video`**
    - 位置：`src/media/MediaProbeService.cpp:78-127, 174-176`
    - 根因：未检查 `disposition.attached_pic`，含专辑封面的 MP3/FLAC/M4A 会填充 `videoStreams`，使 `hasVideo()` 为 `true`。
    - 修复：识别 `attached_pic == 1` 并单独归类，不计入有效视频流。

21. **`CorruptedVideoScanner` 忽略 FFmpeg 退出码 + `UntruncLocator::waitForScan` 缺失二进制必卡 5 秒**
    - 位置：`src/media/CorruptedVideoScanner.cpp:604`、`src/repair/UntruncLocator.cpp:35-63`
    - 根因：`CorruptedVideoScanner` 用 `Q_UNUSED(exitCode)` 放过非零退出（参数错误/权限失败也报成功）；`UntruncLocator::scanAsync()` 仅在状态变更时发 `availabilityChanged`，缺失 `untrunc` 时 `waitForScan(5000)` 必在嵌套 `QEventLoop` 中卡满 5 秒。
    - 修复：校验 `exitCode == 0`；为 `UntruncLocator` 新增无条件发射的 `scanCompleted()` 信号并避免 UI 线程嵌套事件循环。

---

### 3.3 应用页面、Studio 弹窗与国际化（`ui-pages` & `ui-dialogs-i18n`）

22. **多处 UI 控件接线失效或静默丢弃用户操作**
    - `BatchOptionsCard::currentOptions()`（`src/app/pages/batch/BatchOptionsCard.cpp:248-315`）：未根据 `m_hwAccelCheck` 填充 `opts.hwAccel`（对比 `ConvertCodecCard.cpp:240-241`）。
    - `BatchPipelineCard`（`src/app/pages/batch/BatchPipelineCard.cpp:89-96, 324-334`）：裁剪比例预设下拉框 `m_pipeCropPresetCombo` 完全未接线也未读取；保存模板调用无参 `currentPipelineStep()` 丢弃基础格式/编码/CRF 设置。
    - `SalvageRepairTab`（`src/app/pages/repair/SalvageRepairTab.cpp:95, 250-296`）：输出路径输入框可编辑，但提交时仍使用缓存的旧成员 `m_salvageOutputPath`，手动编辑被静默丢弃。
    - `FilterStudioDialog`（`src/app/dialogs/FilterStudioDialog.cpp:708-715` vs `src/app/pages/video/VideoEffectsTab.cpp:314-319`）：从“视频 → 效果”页打开时未连接 `filtersApplied` 信号，点击“应用到转换”弹窗提示成功并关闭但效果完全丢失。
    - `AudioTagStudioDialog`（`src/app/dialogs/AudioTagStudioDialog.cpp:678-690`）：切换预设时 `m_bitrateCombo` 缺少 `64 kbps` 选项（`VoiceOpus_64k` 静默以 320 kbps 导出），且未同步采样率/声道/无损禁用状态。

23. **多处页面与弹窗中的 FFmpeg 参数构造缺陷**
    - `JoinPage`（`src/app/pages/JoinPage.cpp:216-236`）：间距/边距为 0 时直接回退 `hstack`/`vstack`，不同尺寸图片直接失败（需先统一高/宽或统一走 `buildGridJoin`）。
    - `VideoFramesTab::sequence()`（`src/app/pages/video/VideoFramesTab.cpp:166-172`）：默认序列帧模式 `"frame_%04d.png"` 解析到进程工作目录且无目录选择器，且 `static_cast<int>(m_seqFps->value())` 将 `29.97` 截断为 `29`、`0.5` 截断为 `0`。
    - `BatchPage` 矩阵模式（`src/app/pages/BatchPage.cpp:265-282`）：绕过 `FFmpegCommandBuilder` 硬编码 `-y`、`-crf` 与 `-b:a`，忽略硬件编码与编码器兼容性。
    - `VideoAudioTab`（`src/app/pages/video/VideoAudioTab.cpp:209-220, 241-244`）：BGM 混音硬编码 `[0:a]` 对无音轨视频必败；音频同步 `adelay=%1|%1` 破坏 5.1/7.1 环绕声。
    - `ABCompareDialog::onEvaluateQuality()`（`src/app/dialogs/ABCompareDialog.cpp:279-294`）：未传 `refWidth`/`refHeight` 导致分辨率不一致时评估必败，且吞掉 `res.errorMessage`、未防重复启动。

24. **`SubtitleStudioDialog` AI 识别（Whisper）缺 `-m` 模型参数、进程孤儿化、UI 永久锁死与临时文件泄漏**
    - 位置：`src/app/dialogs/SubtitleStudioDialog.cpp:526-659`
    - 根因：先提取整段 16kHz WAV 才检测 `findWhisperBinary()`；从未填充 `WhisperOptions::modelPath`（`whisper-cli` 缺少 `-m`）；`extractProc` 未存成员指针，关窗时销毁运行中子进程并泄漏 `tempWav`；未清理生成的 `.vtt` 以及硬/软字幕任务写入 `%TEMP%` 的 `burn_sub_*.srt`/`soft_sub_*.srt`；未连接 `QProcess::errorOccurred`，启动失败后按钮永久禁用、进度条无限旋转。
    - 修复：先验证 Whisper 二进制与模型文件；以成员管理提取进程并在析构中终止及清理临时文件；字幕导出复用 `Job` 工作区暂存机制；补全 `errorOccurred` 恢复 UI 状态。

25. **主线程同步阻塞与后台探针线程安全风险**
    - 位置：`SalvageRepairTab.cpp:200`、`ScanRepairTab.cpp:198,355,395`、`BatchFileListCard.cpp:173`（同步递归扫盘）、`ConvertSourceCard.cpp:95-102,139-142`、`VideoPage.cpp:99-106,128-131`、`ImagePage.cpp:161-169,183-186`、`VideoClipTab.cpp:42-55,343-347,491-494`、`AudioTagStudioDialog.cpp:301-308,351-368`
    - 根因：大量页面与析构函数调用同步 `probe()` 或无取消能力的 `waitForFinished()`；`AudioTagStudioDialog` 后台线程直接访问 `m_locator`（与设置页 Rescan 存在数据竞争）。
    - 修复：探针/扫盘/预览全面异步化并引入请求代数令牌（generation token）丢弃过期结果；后台任务启动前值拷贝 `ffprobePath`。

26. **实时语言切换未通知任何已打开弹窗 + `LanguageManager` 不持久化且无英文兜底**
    - 位置：`src/app/MainWindow.cpp:261-299`、`src/i18n/LanguageManager.cpp:16-45`、`src/app/dialogs/LosslessCutDialog.cpp`、`src/app/dialogs/FilterStudioDialog.cpp`
    - 根因：8/8 弹窗均未接入页面 `retranslateUi()` 转发，且 `LosslessCutDialog` 与 `FilterStudioDialog` 连构造函数都未调用 `retranslateUi()`；`LanguageManager` 硬编码默认 `"zh_CN"` 从不读写 `QSettings`，`.qm` 加载失败时卸载翻译器导致界面裸露原始键名（如 `"nav.home"`）而无 `ffmedia_en.qm` 兜底。
    - 修复：在 `LanguageManager` 接入 `AppSettings` 持久化及英文兜底；各宿主页面向存活 `QPointer<Dialog>` 转发 `retranslateUi()`；两弹窗构造末尾补调 `retranslateUi()`。

---

### 3.4 构建打包与测试套件（`build-tests-arch`）

27. **CMake `windeployqt` 路径假设单目录与独立测试目标缺少 Qt 运行时 DLL**
    - 位置：`CMakeLists.txt:229-239, 259-269`
    - 根因：`"${CMAKE_PREFIX_PATH}/bin/windeployqt.exe"` 在 `CMAKE_PREFIX_PATH` 为分号分隔列表（CLion/vcpkg/CI 常见）时直接失败；`--no-compiler-runtime` 与 `--no-translations` 分别导致纯净 Windows 缺少 VC++ 运行时及标准 Qt 对话框维持英文。测试 `POST_BUILD` 仅复制 `Qt6::Test`/`Qt6::Concurrent`，单独构建/运行某测试会因缺少 `Qt6Widgets`/`qwindows.dll` 报 `0xC0000135`。
    - 修复：用 `find_program` 或 `$<TARGET_FILE_DIR:Qt6::qmake>/windeployqt.exe` 定位 `windeployqt`；评估将无界面核心测试与 GUI 依赖解耦或为 CTest 注入 Qt `bin` 到 `PATH`。

28. **`tst_UntruncProcess` 在干净克隆环境下必败**
    - 位置：`tests/tst_UntruncProcess.cpp:37-54`（对比 `.gitignore:57` 忽略 `Others/`）
    - 根因：`testLocatorNonBlockingStartup()` 与 `testLocator()` 无条件断言 `QVERIFY(locator.isAvailable())`，没有 `QSKIP` 或临时模拟可执行文件。
    - 修复：使用 `QTemporaryDir` 创建桩可执行文件验证定位逻辑，对真实二进制检查加 `QSKIP`。

29. **`tst_PresetManager` 与 `tst_BatchPipeline` 直接读写并污染宿主开发者真实 Windows 注册表**
    - 位置：`tests/tst_PresetManager.cpp:97-110`、`tests/tst_BatchPipeline.cpp:206-220`、`src/presets/PresetManager.cpp:9-13`、`src/pipeline/PipelineManager.cpp:9-13`
    - 根因：未注入测试存储后端或调用 `QStandardPaths::setTestModeEnabled(true)` / `QSettings::setPath`，运行单测会直接修改 `HKCU\Software\FFMedia\FFmpeg Media Toolbox`。
    - 修复：为 `PresetManager` / `PipelineManager` 提供可选存储路径/格式构造参数，或在 `initTestCase()` 中切换隔离的 `IniFormat` 临时目录。

---

## 4. P2 中危问题汇总

### 4.1 进程封装、并发与状态一致性
- **后端 5 处 `QProcess::waitForStarted()` 阻塞 UI 线程且跨类共性缺陷**：`FFmpegProcess.cpp:77`、`CorruptedVideoScanner.cpp:365-371`、`UntruncProcess.cpp:64-68`、`MediaSalvageEngine.cpp:80-85`、`VideoQualityEvaluator.cpp:245-252`。共性问题包括：（1）块级 `QString::fromUtf8(readAll...)` 会撕裂多字节中文字符产生 `U+FFFD`；（2）`onFinished()` 未排空残留缓冲，可能丢失末尾 `VMAF`/`SSIM`/`PSNR` 或 `progress=end`；（3）`FailedToStart` 存在双发射 `finished` 或丢失 `errorString()`；（4）`out_time_us=N/A` 误解析为 `0` 导致进度条回跳。
- **硬件回退策略过宽与残留参数**：`FFmpegCommandBuilder::canFallbackToSoftware()`（`L12-61`）未剥离 `-init_hw_device`、`-filter_hw_device`、NVENC `-rc`/`-cq`/`-qp`/旧 preset 与 AMF `-quality`，且假设 `libsvtav1` 存在；`JobQueue::onJobFinished()`（`L517-531`）在输入缺失/磁盘满等非硬件错误时也会盲目软编重试。
- **`JobQueue` 状态与锁竞态**：`startJob()`（`JobQueue.cpp:367-453`）从未发射 `runningCountChanged()` 导致 `hasRunningJobs` 停留在 `false`；`retryJob()`（`L343-359`）`kill()` 旧进程后不等释放 Windows 文件句柄即启动新进程写同一输出文件。
- **`FFmpegLocator` & `FFmpegCapabilities` 阻塞与持久化**：`FFmpegLocator` 构造函数中对自定义路径同步 `probe()` 最长阻塞 10s（`L241-242`）；`resetToAutoDetect()` 失败时未持久化清理状态（`L76-133`）；`~FFmpegCapabilities()` 析构调用 `waitForFinished()` 但 `runScan` 无取消检查（`L12-21`）。
- **`FolderWatcherService` 调度停滞**：`m_pendingFiles` 非空时直接跳过 `scanDirectoryNow()`（`L74-80`），一个 0 字节或卡住的文件会永久阻断新文件发现；`QIODevice::ReadOnly` 在 Windows 写入期间可成功打开，无法可靠判断文件写锁；未监听新增子目录。
- **`PresetManager` / `PipelineManager` 名称注入**：`save()` 未过滤 `/`、`\`（`QSettings` 分组分隔符）且允许覆盖/遮蔽内置预设名称（`PresetManager.cpp:193-242`、`PipelineManager.cpp:198-246`）。

### 4.2 编解码、滤镜与媒体解析边界
- **`formatTime()` 截断亚秒精度**：`FFmpegCommandBuilder.cpp:942-952` 将 `double` 强转 `int`，`1.9s` 变 `00:00:01`，影响裁剪/截屏/GIF/黑边检测。
- **目标体积计算偏差**：`FFmpegCommandBuilder.cpp:118-131` 混用二进制 MiB（`8192`）与十进制 kbps，对无音轨视频仍强制扣减 128k，且 2-Pass 也附加 `-maxrate`/`-bufsize`。
- **`buildPip()` / `buildWatermark()` / `buildVideoJoin()` / `buildGridJoin()` 细节缺陷**：`buildPip()` 用 `-1` 可能产生奇数高度令 `yuv420p` 失败，且未显式 `-map [vout]`；`buildVideoJoin()` 硬编码 `[i:a]` 静音视频必败；`buildGridJoin()` 在 `padding > 0` 且 `backgroundColor` 为空时产生非法 `color=`。
- **`BatchPipeline` 互斥与字幕丢失**：允许 `-c:v copy` 与 `-vf` 共存、`-c:a copy` 与 `-af` 共存、软编 `-preset` 传给硬编器；`BatchPipeline.cpp:257` 用 `subrip` 判断容器支持导致 MP4/MOV/WebM 字幕被丢弃；内置 `Shorts & Reels` 模板直接 `scale=1080:1920` 拉伸变形。
- **`RemuxPolicy` & `OutputEstimate` 遗漏**：`RemuxPolicy::audioCodecsFor()` 缺失 `m4a`/`ogg`/`opus`/`wma`（导致 `canCopyAllStreams()` 恒为 `false`）；`OutputEstimate::audioBitsPerSecond()` 重编码至 Opus 等有损格式时错误沿用无损源（如 1500k FLAC）码率估算。
- **`WhisperPipeline` 本地路径安全**：`WhisperPipeline.cpp:58-59` 检查当前工作目录相对路径 `whisper-cli.exe`/`whisper.exe`（Windows 二进制劫持风险）且仅用 `QFile::exists()`（会匹配同名目录）。
- **`SubtitleEngine` 解析边界**：`parseSrt()` 遇时间戳后缀样式设置会把 `endTimeMs` 置 `0`；`parseVtt()` 可能误解析 `NOTE`/`STYLE`/`REGION` 块；`splitItem()` 对无空格的中文句子把全文复制到拆分后的两条中。
- **其他引擎细节**：`MediaProbeService::probe()` 超时 `kill()` 后缺 `waitForFinished(1000)` 且阻塞最长达 30s；`VideoQualityEvaluator` 输入侧 `-ss` 在不同 GOP 间错帧且把 `inf` PSNR 压成 `100.0`；`CorruptedVideoScanner` 关键词正则易误报含 `error`/`invalid` 的文件名且丢弃跨行 `freezedetect` 时长；`AudioTagEngine` 对仅改标签的 MP3 未加 `-id3v2_version 3` 且 `loudnorm` 排在 `volume` 前面；`UntruncLocator` 缺少异步代数守卫可能覆盖手动 `setCustomPath()`。

### 4.3 UI 视觉、交互与弹窗状态
- **深色模式 Tooltip 白底白字不可读**：`src/main.cpp:26-27` 将 `QPalette::ToolTipBase` 与 `QPalette::ToolTipText` 均设为 `Qt::white`。
- **托盘退出绕过安全确认**：`MainWindow.cpp:178-179` 托盘 `Quit` 直连 `qApp->quit()`，跳过 `closeEvent()` 的运行中任务确认与窗口几何保存；构造函数未设 `windowTitle`，托盘图标依赖未显式设置的 `windowIcon()`。
- **主界面统计与交互偏差**：`HomePage::refreshQueueStatus()`（`L300-303`）把 `Failed`/`Cancelled` 计入 `pending`；`HomePage` 展示拖放提示文案（`home.dropHint`）但未实现 `dragEnterEvent`/`dropEvent`；点击 Rescan 会触发 3 次冗余 `FFmpegCapabilities::scan()`。
- **队列页与转换/批处理卡片状态问题**：`QueuePage` 并发数（1..16 未持久化）与 `SettingsPage`（1/2/4 持久化）彼此不同步；`QueuePage::updateRow()` 更新优先级下拉框未 `blockSignals` 且展开日志时每次进度刷新全量 `setPlainText`；`ConvertCodecCard::rebuildCodecLists()`（`L450-455`）每次异步能力扫描完毕强制勾选硬件加速覆盖用户选择；`BatchOptionsCard::refreshPresetList()` 在 `blockSignals(false)` 之后还原文本触发重载，且 `loadPreset()` 漏掉 `resolution`/`fps`；`AudioPage.cpp:477-480` 过滤视频扩展名漏掉 `.webm`/`.avi`/`.flv`/`.ts`/`.wmv`/`.m4v`；`VideoClipTab` 切换文件未清空旧 `m_keyframes` 且未判 `args.isEmpty()`；`VideoEffectsTab`/`VideoFramesTab` 对 `createCardButton()` 二次塞入布局留下空行；`DamageTimelineSlider` 硬编码 `margin = 10` 且 `mousePressEvent` 双重设值。
- **Studio 弹窗中危缺陷**：`LosslessCutDialog`（`L322,392-423`）与 `FilterStudioDialog`（`L390-392,646-690`）缺 `QProcess::errorOccurred` 导致启动失败按钮永久锁定；`GifStudioDialog` 的“原始比例”（`-1`）为死选项且 WebP/APNG 下循环次数控件被隐藏；`AudioTagStudioDialog::onApplyToAllSelected()` 未置 `userModified = true` 会被后续探针覆盖，且提取封面阻塞主线程并碰撞临时文件名；`PipCompositorDialog`/`GifStudioDialog`/`AudioTagStudioDialog` 的“复制命令”按钮直接 `args.join(" ")` 未对含空格路径加引号；`VideoQualityDialog`/`LosslessCutDialog`/`FilterStudioDialog`/`SubtitleStudioDialog` 存在打开/切换文件同步阻塞与残留旧元数据问题。

### 4.4 i18n 全量自动化核验结论
通过脚本对全部 145 个 C++ 源文件与 `i18n/ffmedia_en.ts`、`i18n/ffmedia_zh_CN.ts` 交叉扫描，结果如下：
- **基础健康度优秀**：两份 `.ts` 文件均精确包含 **789** 个翻译键（`Main` 上下文），0 缺失键、0 重复键、0 unfinished/空值、0 占位符（`%1` 等）不匹配、全仓 **0 处** `tr()`/`qtTrId()`/`qsTrId()` 误用。
- **P2 硬编码可见文案**：
  - **48 处硬编码中文**绕过 `trId()`（34 处位于 5 个 Studio 弹窗：`AudioTagStudioDialog`、`GifStudioDialog`、`LosslessCutDialog`、`PipCompositorDialog`、`SubtitleStudioDialog`；14 处位于弹窗外：`MainWindow.cpp:135`、`AudioPage.cpp:169-184`、`VideoClipTab.cpp:559,561`，另 `SettingsPage.cpp:133` 的 `"English"`/`"中文"` 属语言自称可保留）。
  - **多处硬编码英文 UI 字符串**：位于 `VideoQualityDialog`、`VideoQualityEvaluator`（评级与错误文案）、`FilterStudioDialog`、`SubtitleStudioDialog`、`PipCompositorDialog`、`BatchMatrixCard`、`BatchOptionsCard`、`BatchPipelineCard`、`SalvageRepairTab`、`UntruncRepairTab`、`VideoEffectsTab`、`DamageTimelineSlider`、`HomePage`。
- **P2 `retranslateUi()` 覆盖不全**：6/8 弹窗（`LosslessCutDialog`、`FilterStudioDialog`、`PipCompositorDialog`、`GifStudioDialog`、`AudioTagStudioDialog`、`VideoQualityDialog`）以及 `QueuePage`、`VideoEffectsTab`、`BatchFileListCard`、`ConvertSourceCard`、`ScanRepairTab` 均遗漏部分局部标签、表头、占位符或下拉项。

### 4.5 构建与测试健壮性（P2）
- **测试覆盖空白**：`LanguageManager.cpp` 为唯一无单测的非 UI 核心文件；`src/app/` 下 38 个 UI `.cpp` 文件（含 `ConvertPage` 两遍编码逻辑）覆盖率为 0；`FolderWatcherService`、`UntruncProcess`、`MediaSalvageEngine`、`WhisperPipeline` 仅测了浅层 happy path。
- **`QSKIP` 遮蔽与脆弱断言**：5 个测试文件含 **13 处 `QSKIP`**（无 FFmpeg 时 CTest 默认报 Passed）；`tst_BatchProcessing::queuePauseAndResume` 未验证恢复后任务真实启动；多处依赖固定 `QTest::qWait(200/300)`；`tst_OutputNaming` 与 `tst_CutExport` 未用 `QTemporaryDir` 直接在 `%TEMP%` 或当前目录建文件；12 个纯逻辑测试误用 `QTEST_MAIN` 而非 `QTEST_GUILESS_MAIN` 增加无头 CI 成本。
- **工具链与 CI 缺失**：`CMakeLists.txt` 声明 `cmake_minimum_required(VERSION 3.21)` 与 `CXX_STANDARD 23` 在旧 CMake/MSVC 组合下存在标志分歧；硬编码 `C:/Qt/6.12.0` 与 `6.11.1` 回退路径；无 `.github/workflows/` CI 与安装包脚本；`ffmedia-core` 公开链接 `Qt6::Widgets`/`Qt6::Multimedia` 造成纯逻辑测试过度链接。

---

## 5. P3 低危与清理建议

1. **62 个可安全清理的孤儿翻译键**（`.ts` 中共有 78 个未以字面量 `trId("...")` 出现的键，其中 **16 个为动态引用的活跃键，严禁删除**：`cut.export.{incompatibleCopy,invalidRange,outputExists,unsupportedFormat}`、`pipeline.template.{course,hq60,shorts,skipIntro,watermark}`、`preset.scenario.{audioFlac,audioMp3,bilibili,discord,mobile,web,wechat}`；其余 62 个分布在 `audiotag.*`(32)、`batch.*`(13)、`repair.*`(4)、`common.*`(3)、`player.*`(3)、`convert.*`(2)、`video.*`(2)、`cut.*`(1)、`home.*`(1)、`queue.*`(1) 可清理）。另 `animation.preset.smooth60` 键名与实际值（24fps）不符。
2. **文档漂移与仓库规范**：
   - `README.md` 多处落后于现实：测试套数仍写 `12`（实际 `25`）、误称 `GoogleTest / QTest`（实际仅 `Qt6::Test`）、路径误写 `src/app/main.cpp`（实际 `src/main.cpp`）、多写了未依赖的 `Qt6::Network`、目录树缺失 10+ 新增模块。
   - `AGENTS.md` 仅标注 `Qt 6.11` 且目录树未更新新增子目录。
   - 根目录缺少 `LICENSE` 文件（`README.md` 声明 MIT 协议但仅有 `ElaWidgetTools/LICENSE`），建议补充 `LICENSE`、`THIRD_PARTY_NOTICES` 及 `ElaWidgetTools/PATCHES.md`（记录 `a85314`、`1bc643c` 两处本地补丁）。
   - `git status` 当前处于 `D ffmpeg-media-toolbox-review.md` 与 `?? docs/` 的未暂存移动状态（LF→CRLF），后续整理提交时应规范化换行符。
3. **代码卫生与架构精简**：
   - 拆分 1009 行 `FFmpegCommandBuilder` 巨类并消除与 `BatchPipeline` 的重复水印/参数逻辑。
   - 清理无用成员与旧 QML 残留：`JobQueue::m_probeService`/`m_commandBuilder`、`CorruptedVideoScanner::m_activeFreezeDuration`、`FFmpegCommandBuilder.h:7` 与 `Job.h:11` 的 `QtQmlIntegration/qqmlintegration.h`。
   - 统一 `FFmpegLocator` 使用 `AppSettings::organization()/application()`；为 `Job::fromJson()` 枚举反序列化加边界检查；将 `HomePage`/`AudioPage`/`SettingsPage` 的 C++20 隐式 `[=]` 捕获改为显式捕获；统一 8 个弹窗基类（`ElaDialog` vs `QDialog`）与 `QLabel`/`QListWidget`/`QPlainTextEdit` 等非 Ela 控件。
   - 其他小修复：`buildScreenshot()` 补 `normalizeMuxerFormat()`、`VideoTabBase::enqueue()` 补 `setTotalDuration()`、`JoinPage` 下拉改连 `currentIndexChanged`、`VideoPlayerWidget` 跳帧 seek 钳位至总时长。

---

## 6. 历史审查报告（`docs/ffmpeg-media-toolbox-review.md`）现状对账

| 原级别 | 历史议题 | 当前状态 | 源码实证与残留缺口 |
| --- | --- | --- | --- |
| P0 | CMake 复制 `Others/untrunc/untrunc_x64` 阻断干净克隆 | **部分修复** | `CMakeLists.txt:241-251` 已加 `if(EXISTS ...)`；但 `tests/tst_UntruncProcess.cpp:42,50` 仍强断言 `isAvailable()` 导致干净克隆单测失败。 |
| P0 | 转封装丢弃次音轨与字幕 | **部分修复** | `RemuxPolicy.cpp:126-147` 与 `FFmpegCommandBuilder.cpp:83-98` 已支持多流检测与 `0:v?/0:a?/0:s?`；仍未涵盖附件流 `0:t?` 与转码后 `ffprobe` 校验。 |
| P0 | 输出路径撞名 / `-y` 覆盖 / 原子提交 | **部分修复** | `OutputNaming::ensureUniquePath()` 与 CutExport 暂存发布已落地；但 `FFmpegCommandBuilder` 仍有 20+ 处 `-y`，批处理同秒入队存在 TOCTOU 撞名，普通单步任务未走 `.part` 暂存提交。 |
| P1 | 任务队列暂停语义 | **部分修复** | 已实现队列级暂停新任务调度（`JobQueue::setPaused`）；但无 `JobStatus::Paused` 状态且无法暂停运行中进程。 |
| P1 | `setMaxConcurrent()` 提高后未补位 | **已修复** | `JobQueue.cpp:154-161` 已立即调用 `startNext()`，有 `tst_JobQueue.cpp:163-190` 覆盖。 |
| P1 | `FFmpegProcess` stderr 内存无限增长 | **部分修复** | `FFmpegProcess.cpp:132-145` 已设 128KB/64KB 裁剪、`Job.cpp:125-131` 设 10,000 行上限；仍缺完整日志文件流式落盘，且 10,000 行进度日志拖慢 `jobs.json`。 |
| P1 | 目标体积估算与 2-Pass | **部分修复** | 已加容器开销余量与 `buildConversionTwoPass()`；但 `ConvertPage.cpp:313-328` 误拆两个独立 Job 引发并发竞态且泄漏 pass 日志。 |
| P1 | HDR 转 SDR 完整滤镜链 | **仍存在** | `FFmpegCommandBuilder.cpp:151-153` 仍仅输出裸 `tonemap=<algo>`。 |
| P1 | `QProcess::waitForStarted()` 阻塞 UI | **仍存在** | 仍在 5 个后端类存在（`FFmpegProcess`、`CorruptedVideoScanner`、`VideoQualityEvaluator`、`MediaSalvageEngine`、`UntruncProcess`）。 |
| P2 | 任务持久化与崩溃恢复 | **已修复（核心）** | `JobQueue.cpp:33-46,89-145` 已实现 `QSaveFile` 原子落盘与重启 `Running`→`Cancelled` 恢复（需按 P1-8 做防抖与日志瘦身）。 |

---

## 7. 已验证的工程亮点（重构时请务必保留）

1. **零 Shell 注入**：全仓所有外部命令（`ffmpeg`/`ffprobe`/`untrunc`/`whisper-cli`）全部通过 `QProcess::start(program, QStringList)` 执行，无 `cmd.exe`/`sh -c` 拼接。
2. **CutExport 安全发布架构**：`CutExportBuilder` + `JobQueue` 的工作区令牌、防路径穿越检查（`isWorkspaceFileName`）、同文件系统 `QTemporaryDir` 与完成后 `rename()` 发布，是整个项目最值得推广至两遍编码与普通转码的范式。
3. **严格的 `trId()` 规范与启动顺序**：`src/main.cpp` 严格遵守 `LanguageManager` → `eApp->init()` → `MainWindow`；全仓 0 处 `tr()`/`qtTrId()` 误用，两份 `.ts` 789 键完全对称且占位符 100% 一致。
4. **良好的弹窗与播放器资源管理**：`ConvertPage`/`AudioPage`/`Video*Tab` 统一使用 `QPointer<Dialog>` + `Qt::WA_DeleteOnClose`；`VideoPlayerWidget` 采用惰性初始化与安全析构断连；`JobQueue` 通过 `QPointer<Job>` 和 `deleteLater()` 规避异步回调悬空指针。

---

## 8. 建议修复路线图

### Sprint 1：阻断修复与安全止血（预计最优先）
1. **构建与测试基线**：移除 `CMakeLists.txt:18-23` 硬编码中文 `/showIncludes`（P0-1）；修复 `windeployqt` 路径解析（P1-27）；修复 `tst_UntruncProcess` 干净克隆失败与 `tst_PresetManager`/`tst_BatchPipeline` 宿主注册表污染（P1-28/29），配置 GitHub Actions Windows CI 并实跑 25 项 CTest。
2. **必败/崩溃与安全漏洞**：修复 `VideoQualityEvaluator` 多指标 `split`（P0-2）及全部空 `m_locator`/`m_queue` 守卫（P0-3）；修复 `escapeFilterPath()`/`lut3d` 单引号转义、`BatchExportMatrix::sanitizeSubPath()` 目录穿越与 `SmartCutEngine` concat 换行注入（P1-3/11/19）。
3. **核心 FFmpeg 正确性**：修复 `buildSubtitleBurnin()` `[0:v][1:s]`、`buildTrim()`/`buildGif()` `-ss`/`-to`、`BatchPipeline` `"copy"` 误转硬编、两遍编码改用 `Job::setCommandSequence()`、以及 `FolderWatcherService` 输出目录死循环防护（P1-1/2/7/9/12）。

### Sprint 2：并发、稳定度与引擎完善
1. **队列与异步化**：消除 `FFmpegLocator::autoDetectAsync()` `QPointer` 竞态（P1-5）；解决 `JobQueue` 互递归、`cancelAll()` 风暴、`runningCountChanged()` 缺失与 `jobs.json` 防抖瘦身（P1-6/8）；将 5 个后端类的 `waitForStarted()` 改为纯异步信号驱动并统一 `QByteArray` UTF-8 行缓冲。
2. **媒体与专项引擎**：修复 HDR `zscale`+`tonemap` 链（P1-4）、`MultiTrackCompositor` 静音输入与 `borderColor` 校验（P1-16）、`AnimatedImageEngine` `PingPong`/循环/OOM（P1-15）、`AudioTagEngine` 封面容器兼容（P1-17）、`SubtitleEngine` BOM 与保存校验（P1-18）、`UntruncProcess`/`MediaSalvageEngine` 误报成功（P1-13/14）、`MediaProbeService` 封面流误判（P1-20）。
3. **批处理与输出防撞**：为 `OutputNaming::ensureUniquePath()` 增加批量预留集合防撞名（P1-10），并逐步推广 `.part`/暂存原子提交。

### Sprint 3：UI 接线、i18n 闭环与文档收尾
1. **UI 与弹窗修复**：修复 `BatchOptionsCard` 硬解接线、`BatchPipelineCard` 裁剪预设/模板保存、`SalvageRepairTab` 手动输出路径、`FilterStudioDialog` 信号接线、`AudioTagStudioDialog` 64kbps 预设与线程安全、`SubtitleStudioDialog` Whisper 流程与临时文件清理（P1-22/23/24/25），修复 `main.cpp` Tooltip 白底白字与托盘退出确认。
2. **i18n 完整闭环**：`LanguageManager` 接入 `QSettings` 持久化与英文兜底，向 8 个弹窗转发 `retranslateUi()`，消除 48 处中文硬编码与英文硬编码，清理 62 个孤儿键（保留 16 个动态键）。
3. **文档与仓库规范**：同步更新 `README.md`、`AGENTS.md`，补齐根目录 `LICENSE` 与 `ElaWidgetTools/PATCHES.md`，规范提交 `docs/ffmpeg-media-toolbox-review.md` 移动与本报告。

---

## 9. Helium 优化落地与实测验证记录（2026-12-24）

在完成全量审查后，已通过 4 路 `Gemini Helium (High)` 并行实施（严格按互不重叠文件所有权拆分）并由协调员在本机执行 MSVC 19.51 + Ninja + Qt 6.12.0 全量编译与 25 项 CTest 实测验证，全部核心阻断与高危问题已落地并验证通过：

- **构建与测试实测结论**：
  - 全量编译（`cmake --preset default` / `RelWithDebInfo`）：**0 编译错误、0 编译警告**；`ffmedia_en.qm` 与 `ffmedia_zh_CN.qm` 各生成 **727 条已完成翻译（0 unfinished）**。
  - 针对 P0-1 的额外实测发现：仅删除硬编码中文前缀会导致在启用 `/utf-8` 的中文 MSVC 上 `cl.exe` 输出 UTF-8 前缀而 CMake 默认探测为 GBK 字节引发 14.7 MB 刷屏；最终在 `CMakeLists.txt` 中采用带 `ENCODING UTF-8` 的 `/utf-8 /showIncludes` 动态探针，实测中文 MSVC 下 0 刷屏且天然兼容英文及任意区域 MSVC。
  - 自动化测试（`ctest --preset default`）：**25/25 全部通过（100%，耗时 81.33s）**，含干净克隆下（无 `Others/untrunc/untrunc_x64`）的 `UntruncProcess`、以及 `JobQueue`、`CutExport`、`Parsers`、`FFmpegCommandBuilder`、`VideoQualityEvaluator`、`BatchProcessing`、`SubtitleEngine`、`AudioTagEngine` 等全部新增回归用例。
- **已闭环修复汇总（变更 106 个已跟踪文件 + 4 处新增文档/CI/协议文件）**：
  - **全部 3 项 P0**：跨区域 `/utf-8` + `/showIncludes` 动态探针（`CMakeLists.txt`）、`VideoQualityEvaluator` 多指标 `split` 滤镜图与 `-an`、以及 4 处空 `m_locator`/`m_queue` 守卫。
  - **29 项 P1 核心修复**：硬字幕 `[0:v]subtitles=...`、`buildTrim`/`buildGif` `-t` 时长、`escapeFilterPath`/`lut3d` `av_get_token` 单引号转义、HDR `zscale`+`tonemap` 线性光链、`FFmpegLocator` 无跨线程 `QPointer` 竞态与 `detectionFinished`、`JobQueue` 重入防呆/`cancelAll` 批量取消/250ms 持久化防抖/200 行日志上限/`runningCountChanged`、`ConvertPage` 两遍编码合入单任务 `setCommandSequence()`、`BatchPipeline` 保留 `"copy"`、`OutputNaming` 预留防撞名、`BatchExportMatrix` 防目录穿越、`FolderWatcherService` 阻断输出目录死循环、`UntruncProcess`/`MediaSalvageEngine` 防旧文件误报成功、`AnimatedImageEngine` `-t` 前置与循环参数修复、`MultiTrackCompositor` `borderColor` 校验与静音降级、`AudioTagEngine` 封面容器过滤与 `attached_pic` 提取、`SubtitleEngine` UTF-8 BOM/ASS 转义/CJK 拆分、`CutExportBuilder`/`SmartCutEngine` 5.1 声道 `adelay:all=1`/VP9 `-b:v 0`/AVCC 守卫/防 `ffconcat` 换行注入、`MediaProbeService` `attached_pic` 排除、`CorruptedVideoScanner` 退出码校验、`UntruncLocator` 无条件 `scanCompleted()`、`LanguageManager` 持久化与英文兜底及弹窗实时 `retranslateUi()`、全部 UI/弹窗断线控件修复、以及 `tst_UntruncProcess` 干净克隆修复与 `tst_PresetManager`/`tst_BatchPipeline` 临时 INI 隔离。
  - **关键 P2/P3 与工程卫生**：`main.cpp` 深色 Tooltip 白底白字修复、`MainWindow` 托盘安全退出与去重能力扫描、`HomePage` 队列计数修复、`QueuePage` 增量日志与信号防抖、对称清理 62 个无用 `.ts` 孤儿键（保留全部 16 个动态键）、新增 `CMakePresets.json` 多配置预设、`.github/workflows/windows-ci.yml`、MIT `LICENSE`、`ElaWidgetTools/PATCHES.md`，并同步更新 `README.md` 与 `AGENTS.md`。
- **遗留后续项（低风险 P2/P3，待下一轮按需收口）**：
  - 将 5 个后端类剩余 `QProcess::waitForStarted()` 彻底迁移为纯异步信号启动（及部分页面打开大文件时的同步 `probe()` 异步化）。
  - 为 `MainWindow::confirmAndQuit()` 及弹窗/页面残留的硬编码中英文字符串补充新的 `trId(...)` 键并完善 6 个弹窗局部标签的 `retranslateUi()`。
  - 拆分 1009 行 `FFmpegCommandBuilder` 巨类、清理旧 QML 残留头文件，以及按需将普通单步转码推广至 `.part` 暂存提交。
