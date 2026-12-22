# ffvoice-engine

[![CI](https://github.com/chicogong/ffvoice-engine/workflows/CI/badge.svg)](https://github.com/chicogong/ffvoice-engine/actions/workflows/ci.yml)
[![Release](https://github.com/chicogong/ffvoice-engine/workflows/Release/badge.svg)](https://github.com/chicogong/ffvoice-engine/actions/workflows/release.yml)
[![PyPI version](https://img.shields.io/pypi/v/ffvoice.svg)](https://pypi.org/project/ffvoice/)
[![Python versions](https://img.shields.io/pypi/pyversions/ffvoice.svg)](https://pypi.org/project/ffvoice/)
[![Platform](https://img.shields.io/badge/Platform-macOS%20|%20Linux%20|%20Windows-lightgrey.svg)](https://github.com/chicogong/ffvoice-engine/releases)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-blue.svg)](https://en.cppreference.com/w/cpp/20)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](https://opensource.org/licenses/MIT)

[English](README.md) | **简体中文**

> 🎙️ **面向 AI Agent 的离线语音识别与说话人分离引擎** —— Whisper 转写 · 实时字幕 · MCP Server · CLI · Python 绑定 · 100% 本地运行，音频绝不上云。

![ffvoice demo — 约 12 行 Python 实现离线语音转写](docs/ffvoice-demo.gif)

---

## 为什么用 ffvoice？

**诚实定位**：ffvoice 是一个**集成层**，而非新的 ASR 引擎。它原样内嵌 [whisper.cpp](https://github.com/ggerganov/whisper.cpp)，不修改其识别精度或推理速度。ffvoice 带来的是一条**开箱即用、预连接的完整管道**——麦克风采集 → RNNoise 降噪 → VAD 分段 → Whisper ASR → 说话人分离 → 实时字幕 / WAV / FLAC / 字幕输出——打包成 C++20 SDK、Python 绑定、CLI，外加一个 **MCP Server**，让 Claude Desktop、Claude Code 等 AI Agent 只需一条 `pip install` 或 `cmake` 构建即可开箱即用地转写本地音视频。

![ffvoice-engine 端到端离线音频处理管道架构](docs/assets/pipeline-architecture.svg)

### 解决的痛点

| 痛点 | ffvoice 方案 |
|------|-------------|
| **隐私与合规** —— 音频不能离开本机（GDPR、HIPAA、企业内网规范） | 100% 离线运行，音频绝不上传 |
| **云端费用** —— 商业语音 API 按分钟计费（规模化约 $0.01–$0.024/分钟） | 零按量费用，完全运行在自有硬件上 |
| **胶水代码** —— 自己串联 PortAudio + RNNoise + VAD + whisper.cpp + FLAC 动辄耗时数天 | 全部预连接并经过端到端测试，一个 SDK 搞定 |
| **断网 / 离线环境** —— 嵌入式设备、内网隔离环境、弱网现场 | 零网络依赖，全链路离线可用 |
| **本地响应** —— 云端往返引入网络抖动 | 采集与推理留在端侧；可在目标硬件上实测端到端延迟 |

### 不做什么（边界声明）

- ffvoice **不会**提升 whisper.cpp 本身的词错率（WER）或推理吞吐；Whisper `tiny` 精度如何，ffvoice 就如何。
- ffvoice **不会**在纯推理速度上超越 [sherpa-onnx](https://github.com/k2-fsa/sherpa-onnx) 等专用推理运行时。
- ffvoice **不提供**自定义热词增强或声学模型微调。

如果你的唯一诉求是极限 ASR 精度或吞吐，建议直接评估 whisper.cpp 或专用推理引擎；ffvoice 的价值在于**预集成、可直接落地的完整管道**。

---

## 使用场景与核心对比

### 典型场景

- **会议记录** —— 本地离线转写会议录音/视频，说话人分离标注“谁在何时说了什么”，自动导出字幕
- **在线教育** —— 录制课程并生成多语言 SRT / VTT / JSON 字幕
- **播客制作** —— 高质量录音 + RNNoise 深度学习降噪 + 自动文字稿
- **音频采集** —— 低延迟采集 + FLAC 无损压缩（体积比 WAV 小 2–3 倍）
- **本地语音 Agent** —— 为私有 AI 工作流提供本地离线 ASR 与 MCP 工具调用
- **实时字幕** —— 边录边输出滚动 partial / final 字幕事件

### 核心优势对比

**对比商业云服务（Azure / Google Cloud / Deepgram）**：
- 100% 离线保护隐私，零 API 费用
- 无网络往返，延迟仅取决于本地硬件、模型尺寸与音频长度
- MIT 协议开源，可免费商用

**对比 FFmpeg 命令行**：
- 内置边录边转写与 VAD 智能分段
- 集成 RNNoise 深度学习语音降噪
- 提供可嵌入的 C++20 SDK 与 Python 绑定，而非黑盒命令行

**对比纯 Python 包装方案**：
- C++20 零拷贝原生管道，无 Python 胶水层开销
- 可编译为单一原生可执行文件，不依赖 Python 环境
- 识别精度与上游 whisper.cpp 完全一致

---

## 当前状态 (v0.8.5)

四个集成层路线图阶段已全部交付，并已发布至 PyPI（macOS ARM64 / Linux `manylinux_2_39` / Windows x64，Python 3.10–3.14）；项目当前处于**稳定维护模式**。

| 能力 | 状态 |
|------|------|
| 音频采集 / WAV·FLAC 输出 / 音频增强（归一化·高通·RNNoise） | ✅ 稳定 |
| 离线语音识别（Whisper ASR — 纯文本 / SRT / VTT / JSON，含词级时间戳） | ✅ 稳定 |
| 滚动字幕流（`LiveCaptioner` — partial/final 字幕事件，支持取消与 `reset()`） | 🧪 实验性（需监控丢样计数） |
| 说话人分离（`Diarizer` — 基于 `sherpa-onnx`，可选 `-DENABLE_DIARIZATION=ON`） | ✅ 稳定 |
| AI Agent 集成（CLI 硬化 + MCP Server 5 个工具，含模型 LRU 缓存与 FFmpeg 抽音） | ✅ 稳定 |
| 自动化测试套件：**296 个 C++ + 155 个 Python** 单元测试，三端 CI 全绿 | ✅ 全部通过 |

完整发版记录见 [CHANGELOG.md](CHANGELOG.md)。

---

## 快速开始（Python 推荐）

### 安装

```bash
pip install ffvoice                    # 核心：转写 / VAD / 采集 / 混音
pip install 'ffvoice[mcp]'             # + MCP Server（供 AI Agent 调用）
pip install 'ffvoice[diarization]'     # + 说话人分离（免编译、全平台）
```

> **说话人分离免编译**：`[diarization]` 扩展直接通过 `sherpa-onnx` 预编译包提供说话人分离，无需从源码编译 ONNX Runtime；Whisper 与说话人分离模型在首次使用时自动下载至 `~/.cache/ffvoice/`。

### 平台兼容性

| 平台 | PyPI Wheel | 安装方式 | 状态 |
|------|-----------|---------|------|
| **Apple Silicon (M1–M4)** | ✅ ARM64 | `pip install ffvoice` | ✅ 原生支持 |
| **Linux x86_64** | ✅ `manylinux_2_39` | `pip install ffvoice` | ✅ 原生支持 |
| **Windows x86_64** | ✅ `win_amd64` | `pip install ffvoice` | ✅ 原生支持（MSVC 下禁用 RNNoise） |
| **Intel Mac** | ❌ 仅源码 | `pip install .` | ⚠️ 需从源码构建 |

- **Rosetta 2 说明**：ARM64 wheel 不兼容 Rosetta 环境下的 `x86_64` Python。请确认 `python -c "import platform; print(platform.machine())"` 输出 `arm64`，或使用 `arch -arm64 python3 -m pip install ffvoice`。

### Python 示例

```python
import ffvoice
import numpy as np

# 1. 离线语音识别（含词级时间戳）
config = ffvoice.WhisperConfig()
config.model_type = ffvoice.WhisperModelType.TINY
config.word_timestamps = True

asr = ffvoice.WhisperASR(config)
asr.initialize()

for seg in asr.transcribe_file("audio.wav"):
    print(f"[{seg.start_ms}ms - {seg.end_ms}ms] {seg.text}")
    for word in seg.words:
        print(f"  [{word.start_ms}-{word.end_ms}ms] {word.text}")

# 2. 直接转写 NumPy int16 数组（零拷贝传递）
audio = np.zeros(48000, dtype=np.int16)
segments = asr.transcribe_buffer(audio)

# 3. RNNoise 深度学习降噪
rnnoise = ffvoice.RNNoise(ffvoice.RNNoiseConfig())
rnnoise.initialize(sample_rate=48000, channels=1)
frame = np.random.randint(-1000, 1000, 256, dtype=np.int16)
rnnoise.process(frame)  # 原地处理
vad_prob = rnnoise.get_vad_probability()

# 4. 实时麦克风采集
def audio_callback(audio_array):
    print(f"收到 {len(audio_array)} 个采样")

ffvoice.AudioCapture.initialize()
capture = ffvoice.AudioCapture()
capture.open(sample_rate=48000, channels=1, frames_per_buffer=256)
capture.start(audio_callback)
# ... 录制中 ...
capture.stop()
capture.close()
ffvoice.AudioCapture.terminate()

# 5. 多音轨混音与无锁环形缓冲区
mixer = ffvoice.AudioMixer()
mixer.initialize(sample_rate=48000, channels=2)
track = mixer.add_track(gain=1.0, pan=0.0)
mixed = mixer.mix_block({track: np.zeros(480, dtype=np.int16)})

ring = ffvoice.RingBuffer(capacity=4096)
ring.push_bulk(np.zeros(1024, dtype=np.int16))
chunk = ring.pop_bulk(512)
```

完整 Python API 文档、16+ 代码示例与 Jupyter 教程见 [`python/README.md`](python/README.md)。

---

## AI Agent 集成 — MCP Server 与 Agent Skill

ffvoice 内置 [MCP (Model Context Protocol)](https://modelcontextprotocol.io/) 本地 stdio 服务器，让 Claude Desktop、Claude Code 等 AI Agent 直接调用本地离线语音能力，**全程无需联网，音频数据绝不离开本机**。

![ffvoice MCP Server 本地 AI Agent 调用流程图](docs/assets/mcp-agent-workflow.svg)

### 安装

```bash
pip install 'ffvoice[mcp]'                # MCP Server
pip install 'ffvoice[mcp,diarization]'    # + 说话人分离工具
```

### 提供的 MCP 工具

| 工具 | 说明 |
|------|------|
| `transcribe_file` | 转写本地音视频文件（原生支持 WAV/FLAC；MP4/MOV/MKV/WebM/MP3/M4A/AAC/OGG 自动经 FFmpeg 抽音），支持进程内 LRU 模型缓存、语言选择、模型尺寸与词级时间戳 |
| `transcribe_file_with_diarization` | 转写并标注说话人（每段带 `speaker_id`），同样支持 FFmpeg 音视频直连与模型缓存（需 `pip install 'ffvoice[diarization]'`） |
| `capture_and_transcribe` | 录制指定时长的麦克风音频并实时转写（内置 VAD 分段 + 可选 RNNoise 降噪） |
| `capture_and_caption` | 录制麦克风音频并输出实时滚动字幕事件（`LiveCaptioner` partial / final） |
| `list_audio_devices` | 列出所有可用音频输入/输出设备与默认设备 ID |

### 接入 Claude Desktop

将以下配置粘贴到 Claude Desktop 的 `claude_desktop_config.json`：

```json
{"mcpServers": {"ffvoice": {"command": "ffvoice-mcp", "args": []}}}
```

重启 Claude Desktop 后，即可直接在对话中转写本地音视频或录制语音。

### 内置 Claude Agent Skill

仓库自带 **Claude Agent Skill**（[`.claude/skills/ffvoice-transcription/`](.claude/skills/ffvoice-transcription/)），在 Claude Code 中打开本仓库即会被自动发现，无需额外配置即可教会 Agent 何时以及如何调用 ffvoice 的 MCP 工具与 CLI。

---

## C++20 编译与 CLI 使用

### 依赖

- CMake 3.20+，C++20 编译器（GCC 10+、Clang 12+、MSVC 2019+）
- FFmpeg 4.4+（`libavcodec`、`libavformat`、`libavutil`、`libswresample`）
- PortAudio 19.7+、FLAC 1.5+
- **whisper.cpp** 与 **RNNoise**（可选，CMake `FetchContent` 自动拉取）

```bash
# macOS
brew install cmake ffmpeg portaudio flac

# Ubuntu / Debian
sudo apt-get install cmake build-essential \
  libavcodec-dev libavformat-dev libavutil-dev libswresample-dev \
  portaudio19-dev libflac-dev
```

```powershell
# Windows (vcpkg)
git clone https://github.com/Microsoft/vcpkg.git C:\vcpkg
C:\vcpkg\bootstrap-vcpkg.bat
C:\vcpkg\vcpkg install ffmpeg:x64-windows portaudio:x64-windows libflac:x64-windows
set CMAKE_TOOLCHAIN_FILE=C:\vcpkg\scripts\buildsystems\vcpkg.cmake
```

### 编译

```bash
# Linux / macOS（启用 RNNoise + Whisper）
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release -DENABLE_RNNOISE=ON -DENABLE_WHISPER=ON
make -j$(nproc)
```

```powershell
# Windows（MSVC 不支持 VLA，需关闭 RNNoise）
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release -DENABLE_WHISPER=ON -DCMAKE_TOOLCHAIN_FILE=C:\vcpkg\scripts\buildsystems\vcpkg.cmake
cmake --build . --config Release
```

### CLI 常用命令

```bash
# 查看音频设备 & 录制增强后的 FLAC
./build/ffvoice --list-devices
./build/ffvoice --record -o studio.flac --highpass 80 --rnnoise --normalize -t 30

# 离线转写（TXT / SRT / VTT / JSON 含词级时间戳）
./build/ffvoice --transcribe recording.wav -o transcript.txt
./build/ffvoice --transcribe recording.wav --format srt -o subtitles.srt
./build/ffvoice --transcribe recording.wav --format json --language zh -o transcript.json

# 实时 VAD 转写与滚动字幕流
./build/ffvoice --record -o speech.wav --rnnoise-vad --transcribe-live -t 60
./build/ffvoice --record -o talk.wav --live-captions --partial-interval 300 -t 60

# 说话人分离（需 -DENABLE_DIARIZATION=ON 构建）
./build/ffvoice --transcribe meeting.wav --diarize --num-speakers 2 --format json -o meeting.json
```

> ⚠️ **LiveCaptioner 边界**：音频采集/VAD 已与 Whisper 推理解耦，通过有界队列实现 final 优先、generation 取消、whisper.cpp 协作式中止与旧结果抑制；`reset()` 可在停止后复用已加载模型。但 partial 仍是重转写累计语音，不等同于增量流式解码。调用方必须检查 input drop、cancel、inference job drop 与 final job drop 计数，任何 final drop 都应视为会话完整性失败。

> ⚠️ **说话人分离边界**：默认 speaker embedding 模型面向**英文**调优。处理中文或中英混合音频时，请在 `transcribe_file_with_diarization`（或 `make_diarizer`）中传入 `embedding="multilingual"`，首次使用会自动下载中英双语模型。已知说话人数时建议显式传入 `--num-speakers N`。

---

## 项目结构

```text
ffvoice-engine/
├── CMakeLists.txt
├── include/ffvoice/          # C++20 公共头文件
├── src/
│   ├── audio/                # AudioCaptureDevice、AudioMixer、RNNoise、VAD、Whisper、LiveCaptioner、Diarizer
│   ├── media/                # WavWriter、FlacWriter
│   └── utils/                # RingBuffer、AudioConverter、SubtitleGenerator、SignalGenerator、Logger
├── apps/cli/                 # 原生 ffvoice CLI
├── python/                   # pybind11 绑定、MCP Server (ffvoice-mcp)、Python 测试
├── tests/                    # 296 个 Google Test C++ 单元测试
├── .claude/skills/           # 内置 Claude Agent Skill
└── docs/                     # 文档指南、演示 GIF 与架构 SVG 图
```

---

## 路线图

- ✅ **Milestone 1–6**：基础采集 → RNNoise 增强 → 离线 Whisper ASR → 实时 VAD 转写 → 性能优化 → AudioMixer / RingBuffer / 词级时间戳。
- ✅ **集成层路线图（v0.8.5，稳定维护模式）**：
  - **Phase 1 — Agent 集成**：CLI 硬化 + MCP Server（进程内 LRU 模型缓存 + FFmpeg 音视频自动抽音）。
  - **Phase 2 — 滚动字幕流**（`🧪 实验性`）：`LiveCaptioner` 异步队列、final 优先、generation 取消与 `reset()`。
  - **Phase 3 — 说话人分离**：`sherpa-onnx` 离线 diarization（英文与中英双语 embedding），CLI `--diarize` 与 MCP `transcribe_file_with_diarization`。

完整变更历史见 [CHANGELOG.md](CHANGELOG.md)。

---

## 开发与测试

主分支：`main` · C++20（Google C++ Style Guide，`clang-format` / `clang-tidy`）· Python（`flake8` 单行 <= 100 字符）。

```bash
# C++ 单元测试
cmake -B build -DBUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j$(nproc)
ctest --test-dir build --output-on-failure

# Python 单元测试
pytest python/tests -q
```

<details>
<summary>📦 模块实现细则（点击展开）</summary>

- **AudioCaptureDevice**：基于 PortAudio 的跨平台回调采集，支持设备枚举、256 帧低延迟缓冲、单/双声道、默认 48 kHz。
- **WavWriter / FlacWriter**：手写 RIFF/WAV（PCM 16-bit）与 libFLAC 1.5 流式编码（压缩级别 0–8，16/24-bit，无损压缩比 1.5–3x）。
- **AudioProcessor 处理链**：就地处理框架，串联 `HighPassFilter`（一阶 IIR，默认 80 Hz）、`VolumeNormalizer`（RMS 自动增益与平滑启停）以及可选 `RNNoiseProcessor`（480 采样 10 ms 帧，约 20 dB 语音降噪，~8% CPU）。
- **WhisperProcessor**：内嵌 `whisper.cpp`（TINY/BASE/SMALL/MEDIUM/LARGE），自动重采样至 16 kHz float 单声道，支持 TXT/SRT/VTT/JSON 与词级时间戳、缓冲区复用、RTF 计时及 5 档自适应 VAD 灵敏度。
- **AudioConverter / SubtitleGenerator / SignalGenerator**：线性插值重采样、int16↔float 与双声道转单声道、SRT/VTT 时间戳格式化，以及正弦波/静音/白噪声测试信号生成。

</details>

### 测试覆盖

- **当前 296 个 C++ 单元测试 + 155 个 Python 测试，全部通过**。
- CI 矩阵覆盖 **Linux / macOS / Windows × Python 3.10–3.14**。

---

## 贡献与反馈

欢迎提交 Issue 或 PR，详情请参阅 [CONTRIBUTING.md](CONTRIBUTING.md) 与 [CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md)。

- 📖 **文档**：[docs/](docs/)
- 💬 **讨论**：[GitHub Discussions](https://github.com/chicogong/ffvoice-engine/discussions)
- 🐛 **问题反馈**：[GitHub Issues](https://github.com/chicogong/ffvoice-engine/issues)
- 🌐 **主页 / 联系**：[chico.aimake.cc](https://chico.aimake.cc)

---

## 许可证与致谢

本项目采用 [MIT 许可证](LICENSE)。感谢 [FFmpeg](https://ffmpeg.org/)、[PortAudio](http://www.portaudio.com/)、[FLAC](https://xiph.org/flac/)、[whisper.cpp](https://github.com/ggerganov/whisper.cpp)、[RNNoise](https://github.com/xiph/rnnoise)、[sherpa-onnx](https://github.com/k2-fsa/sherpa-onnx) 与 [Google Test](https://github.com/google/googletest)。

---

## Star History

[![Star History Chart](https://api.star-history.com/svg?repos=chicogong/ffvoice-engine&type=Date)](https://star-history.com/#chicogong/ffvoice-engine&Date)
