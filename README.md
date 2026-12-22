# ffvoice-engine

<!-- mcp-name: io.github.chicogong/ffvoice -->

[![CI](https://github.com/chicogong/ffvoice-engine/workflows/CI/badge.svg)](https://github.com/chicogong/ffvoice-engine/actions/workflows/ci.yml)
[![Release](https://github.com/chicogong/ffvoice-engine/workflows/Release/badge.svg)](https://github.com/chicogong/ffvoice-engine/actions/workflows/release.yml)
[![PyPI version](https://img.shields.io/pypi/v/ffvoice.svg)](https://pypi.org/project/ffvoice/)
[![Python versions](https://img.shields.io/pypi/pyversions/ffvoice.svg)](https://pypi.org/project/ffvoice/)
[![Platform](https://img.shields.io/badge/Platform-macOS%20|%20Linux%20|%20Windows-lightgrey.svg)](https://github.com/chicogong/ffvoice-engine/releases)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-blue.svg)](https://en.cppreference.com/w/cpp/20)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](https://opensource.org/licenses/MIT)

**English** | [简体中文](README.zh-CN.md)

> 🎙️ **Offline speech-to-text & speaker diarization for AI agents** — Whisper ASR, live captioning, an MCP server, a CLI, and Python bindings. 100% on-device, zero cloud API.

![ffvoice demo — offline speech-to-text in ~12 lines of Python](docs/ffvoice-demo.gif)

---

## Why ffvoice?

**The honest pitch**: ffvoice is an **integration layer**, not a new ASR engine. It embeds [whisper.cpp](https://github.com/ggerganov/whisper.cpp) as-is and makes no changes to its accuracy or inference speed. What ffvoice adds is a **batteries-included, pre-wired pipeline** — microphone capture → RNNoise denoising → VAD segmentation → Whisper ASR → speaker diarization → live captions / WAV / FLAC / subtitles — delivered as a single C++20 SDK with Python bindings, a CLI, and an **MCP server** that lets AI agents (Claude Desktop, Claude Code, and others) transcribe audio out of the box via a single `pip install` or `cmake` build.

![ffvoice-engine end-to-end offline audio pipeline architecture](docs/assets/pipeline-architecture.svg)

### Pain Points Addressed

| Pain Point | ffvoice Approach |
|------------|------------------|
| **Privacy & Compliance** — audio must not leave the device (GDPR, HIPAA, enterprise policy) | 100% offline; audio is never transmitted |
| **Cloud Costs** — commercial APIs charge per minute ($0.01–$0.024/min at scale) | Zero per-minute cost; runs on your own hardware |
| **Glue Code** — wiring PortAudio + RNNoise + VAD + whisper.cpp + FLAC yourself takes days | Pre-wired and tested end to end in one SDK |
| **Air-Gapped / Offline** — embedded systems, field laptops, poor connectivity | Fully offline with zero network dependency |
| **Local Responsiveness** — cloud round-trips add network jitter | Capture and inference stay on-device; benchmark end-to-end latency on your target hardware |

### What ffvoice Does NOT Do

- ffvoice does **not** improve whisper.cpp's WER or inference throughput. If Whisper `tiny` gives 12% WER on your audio, ffvoice will too.
- ffvoice does **not** outperform [sherpa-onnx](https://github.com/k2-fsa/sherpa-onnx) or other specialized inference runtimes on raw ASR speed.
- ffvoice does **not** provide custom vocabulary boosting or acoustic model fine-tuning.

If raw ASR accuracy or maximum throughput is your sole concern, evaluate whisper.cpp or specialized runtimes directly. ffvoice's value is the **integrated pipeline**, not the underlying ASR model.

---

## Overview & Use Cases

### Use Cases

- **Meeting Notes** — offline transcription with speaker diarization ("who spoke when") and automatic subtitles
- **Education & Lectures** — record sessions and export multi-language SRT/VTT/JSON captions
- **Podcast Production** — high-quality audio capture + RNNoise neural denoising + auto-generated transcripts
- **Audio Recording** — low-latency capture with lossless FLAC compression (2–3x smaller than WAV)
- **Local Voice Agents** — on-device speech recognition and MCP tool integration for private AI workflows
- **Live Subtitles** — rolling partial/final caption events during microphone capture

### Key Comparisons

**vs. Cloud Speech APIs (Azure / Google Cloud / Deepgram)**:
- 100% offline, private by default, zero per-minute API bills
- No network round-trip; latency depends purely on local hardware, model size, and audio length
- MIT licensed and free for commercial use

**vs. FFmpeg CLI**:
- Built-in live transcription with VAD segmentation
- Integrated RNNoise deep-learning speech denoising
- Embeddable C++20 SDK + Python bindings, not just a black-box CLI

**vs. Pure-Python Wrappers**:
- Native C++20 zero-copy pipeline with minimal glue overhead
- Single standalone CLI binary with no Python runtime required
- Identical accuracy to upstream whisper.cpp

---

## Status (v0.8.5)

All roadmap milestones and integration-layer phases are complete and published to PyPI (macOS ARM64 / Linux `manylinux_2_39` / Windows x64, Python 3.10–3.14). The project is now in **stable maintenance mode**.

| Capability | Status |
|------------|--------|
| Audio capture / WAV & FLAC output / Enhancement (Normalize, High-Pass, RNNoise) | ✅ Stable |
| Offline ASR (Whisper — TXT / SRT / VTT / JSON with word-level timestamps) | ✅ Stable |
| Rolling Captions (`LiveCaptioner` — partial/final events, cancellation, `reset()`) | 🧪 Experimental (monitor drop counters) |
| Speaker Diarization (`Diarizer` via `sherpa-onnx`, optional `-DENABLE_DIARIZATION=ON`) | ✅ Stable |
| AI Agent Integration (hardened CLI + MCP server with 5 tools, LRU model cache & FFmpeg extraction) | ✅ Stable |
| Automated Test Suite: **296 C++ + 155 Python** unit tests passing across CI matrix | ✅ Passing |

See [CHANGELOG.md](CHANGELOG.md) for the full release history.

---

## Quick Start (Python — Recommended)

### Installation

```bash
pip install ffvoice                    # Core: ASR / VAD / Capture / Mixer
pip install 'ffvoice[mcp]'             # + MCP server for AI agents
pip install 'ffvoice[diarization]'     # + Speaker diarization (zero C++ build, cross-platform)
```

> **Zero-build diarization**: The `[diarization]` extra uses `sherpa-onnx` wheels directly — no manual ONNX Runtime compilation required. Whisper and diarization models auto-download to `~/.cache/ffvoice/` on first use.

### Platform Compatibility

| Platform | PyPI Wheel | Install Method | Status |
|----------|-----------|----------------|--------|
| **Apple Silicon (M1–M4)** | ✅ ARM64 | `pip install ffvoice` | ✅ Native |
| **Linux x86_64** | ✅ `manylinux_2_39` | `pip install ffvoice` | ✅ Native |
| **Windows x86_64** | ✅ `win_amd64` | `pip install ffvoice` | ✅ Native (RNNoise disabled on MSVC) |
| **Intel Mac** | ❌ Source only | `pip install .` | ⚠️ Build from source |

- **Rosetta 2 Note**: ARM64 wheels do not run under Rosetta (`x86_64` Python). Verify `python -c "import platform; print(platform.machine())"` prints `arm64`, or run `arch -arm64 python3 -m pip install ffvoice`.

### Python Example

```python
import ffvoice
import numpy as np

# 1. Offline speech-to-text with word-level timestamps
config = ffvoice.WhisperConfig()
config.model_type = ffvoice.WhisperModelType.TINY
config.word_timestamps = True

asr = ffvoice.WhisperASR(config)
asr.initialize()

for seg in asr.transcribe_file("audio.wav"):
    print(f"[{seg.start_ms}ms - {seg.end_ms}ms] {seg.text}")
    for word in seg.words:
        print(f"  [{word.start_ms}-{word.end_ms}ms] {word.text}")

# 2. Transcribe from a NumPy int16 buffer (zero-copy handoff)
audio = np.zeros(48000, dtype=np.int16)
segments = asr.transcribe_buffer(audio)

# 3. Neural noise suppression (RNNoise)
rnnoise = ffvoice.RNNoise(ffvoice.RNNoiseConfig())
rnnoise.initialize(sample_rate=48000, channels=1)
frame = np.random.randint(-1000, 1000, 256, dtype=np.int16)
rnnoise.process(frame)  # in-place
vad_prob = rnnoise.get_vad_probability()

# 4. Real-time microphone capture
def audio_callback(audio_array):
    print(f"Captured {len(audio_array)} samples")

ffvoice.AudioCapture.initialize()
capture = ffvoice.AudioCapture()
capture.open(sample_rate=48000, channels=1, frames_per_buffer=256)
capture.start(audio_callback)
# ... recording ...
capture.stop()
capture.close()
ffvoice.AudioCapture.terminate()

# 5. Multi-track mixer & lock-free RingBuffer
mixer = ffvoice.AudioMixer()
mixer.initialize(sample_rate=48000, channels=2)
track = mixer.add_track(gain=1.0, pan=0.0)
mixed = mixer.mix_block({track: np.zeros(480, dtype=np.int16)})

ring = ffvoice.RingBuffer(capacity=4096)
ring.push_bulk(np.zeros(1024, dtype=np.int16))
chunk = ring.pop_bulk(512)
```

For the full Python API reference, 16+ code examples, and Jupyter tutorials, see [`python/README.md`](python/README.md).

---

## AI Agent Integration — MCP Server & Agent Skill

ffvoice ships with a built-in [Model Context Protocol (MCP)](https://modelcontextprotocol.io/) stdio server so AI agents (such as Claude Desktop and Claude Code) can transcribe local audio/video and identify speakers **100% offline — zero audio bytes ever leave your machine**.

![ffvoice MCP server workflow for AI agents](docs/assets/mcp-agent-workflow.svg)

### Install

```bash
pip install 'ffvoice[mcp]'                # MCP server
pip install 'ffvoice[mcp,diarization]'    # + speaker diarization tool
```

### MCP Tools

| Tool | Description |
|------|-------------|
| `transcribe_file` | Transcribe local audio/video files (native WAV/FLAC; transparent FFmpeg extraction for MP4/MOV/MKV/WebM/MP3/M4A/AAC/OGG), with in-process LRU model caching, language selection, model sizing, and word-level timestamps |
| `transcribe_file_with_diarization` | Transcribe and label speakers (`speaker_id` per segment) with FFmpeg extraction and LRU model caching (requires `pip install 'ffvoice[diarization]'`) |
| `capture_and_transcribe` | Record from a local microphone for a given duration and transcribe with VAD segmentation and optional RNNoise denoising |
| `capture_and_caption` | Capture live microphone audio and emit rolling partial/final caption events via `LiveCaptioner` |
| `list_audio_devices` | List all available audio input/output devices and default device IDs |

### Connect to Claude Desktop

Add this entry to your `claude_desktop_config.json`:

```json
{"mcpServers": {"ffvoice": {"command": "ffvoice-mcp", "args": []}}}
```

Restart Claude Desktop and ask it to transcribe local recordings or capture voice directly in chat.

### Claude Agent Skill

The repository includes a ready-to-use **Claude Agent Skill** ([`.claude/skills/ffvoice-transcription/`](.claude/skills/ffvoice-transcription/)) that is automatically discovered when you open this repo in Claude Code — teaching the agent when and how to invoke ffvoice's MCP tools and CLI.

---

## C++20 Build & CLI Usage

### Dependencies

- CMake 3.20+, C++20 compiler (GCC 10+, Clang 12+, MSVC 2019+)
- FFmpeg 4.4+ (`libavcodec`, `libavformat`, `libavutil`, `libswresample`)
- PortAudio 19.7+, FLAC 1.5+
- **whisper.cpp** & **RNNoise** (optional, auto-fetched via CMake `FetchContent`)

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

### Build

```bash
# Linux / macOS (with RNNoise + Whisper)
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release -DENABLE_RNNOISE=ON -DENABLE_WHISPER=ON
make -j$(nproc)
```

```powershell
# Windows (RNNoise is disabled on MSVC due to VLA)
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release -DENABLE_WHISPER=ON -DCMAKE_TOOLCHAIN_FILE=C:\vcpkg\scripts\buildsystems\vcpkg.cmake
cmake --build . --config Release
```

### CLI Examples

```bash
# Inspect devices & record enhanced FLAC
./build/ffvoice --list-devices
./build/ffvoice --record -o studio.flac --highpass 80 --rnnoise --normalize -t 30

# Offline transcription (TXT / SRT / VTT / JSON with word timestamps)
./build/ffvoice --transcribe recording.wav -o transcript.txt
./build/ffvoice --transcribe recording.wav --format srt -o subtitles.srt
./build/ffvoice --transcribe recording.wav --format json --language zh -o transcript.json

# Live VAD transcription & rolling captions
./build/ffvoice --record -o speech.wav --rnnoise-vad --transcribe-live -t 60
./build/ffvoice --record -o talk.wav --live-captions --partial-interval 300 -t 60

# Speaker diarization (built with -DENABLE_DIARIZATION=ON)
./build/ffvoice --transcribe meeting.wav --diarize --num-speakers 2 --format json -o meeting.json
```

> ⚠️ **LiveCaptioner Boundary**: Audio capture/VAD is decoupled from Whisper inference via a bounded queue with final-priority scheduling, generation cancellation, cooperative whisper.cpp abort, and stale-result suppression; `reset()` reuses the loaded model. Partial events still re-transcribe accumulated speech rather than performing incremental streaming decoding. Callers must inspect input drop, cancel, inference job drop, and final job drop counters — treat any final drop as a session integrity failure.

> ⚠️ **Speaker Diarization Boundary**: The default speaker embedding model is tuned for **English**. For Chinese or mixed-language recordings, pass `embedding="multilingual"` to `transcribe_file_with_diarization` (or `make_diarizer`) to auto-download the built-in Chinese/English bilingual embedding. When the speaker count is known, pass `--num-speakers N` for best accuracy.

---

## Project Structure

```text
ffvoice-engine/
├── CMakeLists.txt
├── include/ffvoice/          # Public C++20 headers
├── src/
│   ├── audio/                # AudioCaptureDevice, AudioMixer, RNNoise, VAD, Whisper, LiveCaptioner, Diarizer
│   ├── media/                # WavWriter, FlacWriter
│   └── utils/                # RingBuffer, AudioConverter, SubtitleGenerator, SignalGenerator, Logger
├── apps/cli/                 # Standalone ffvoice CLI
├── python/                   # pybind11 bindings, MCP server (ffvoice-mcp), Python tests
├── tests/                    # 296 Google Test C++ unit tests
├── .claude/skills/           # Built-in Claude Agent Skill
└── docs/                     # Guides, demo GIF, and architecture SVGs
```

---

## Roadmap

- ✅ **Milestones 1–6**: Audio capture → RNNoise enhancement → Offline Whisper ASR → Live VAD ASR → Performance tuning → AudioMixer / RingBuffer / Word timestamps.
- ✅ **Integration Layer (v0.8.5, Stable Maintenance Mode)**:
  - **Phase 1 — Agent Integration**: Hardened CLI + MCP server with in-process LRU model caching and transparent FFmpeg media extraction.
  - **Phase 2 — Rolling Captions** (`🧪 Experimental`): `LiveCaptioner` async queue, final priority, generation cancellation, and `reset()`.
  - **Phase 3 — Speaker Diarization**: `sherpa-onnx` offline diarization with English + multilingual embeddings, CLI `--diarize`, and MCP `transcribe_file_with_diarization`.

Full history in [CHANGELOG.md](CHANGELOG.md).

---

## Development & Testing

Default branch: `main` · C++20 (Google C++ Style Guide via `clang-format` / `clang-tidy`) · Python (`flake8` <= 100 chars).

```bash
# C++ unit tests
cmake -B build -DBUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j$(nproc)
ctest --test-dir build --output-on-failure

# Python unit tests
pytest python/tests -q
```

<details>
<summary>📦 Implemented Module Details (click to expand)</summary>

- **AudioCaptureDevice**: Cross-platform PortAudio callback capture, device enumeration, 256-frame low-latency buffer, mono/stereo, 48 kHz default.
- **WavWriter / FlacWriter**: Handwritten RIFF/WAV (PCM 16-bit) and streaming libFLAC 1.5 encoder (compression 0–8, 16/24-bit, 1.5–3x lossless compression).
- **AudioProcessor Chain**: Modular in-place `AudioProcessor` framework combining `HighPassFilter` (1st-order IIR, default 80 Hz), `VolumeNormalizer` (RMS AGC with smooth attack/release), and optional `RNNoiseProcessor` (480-sample 10 ms frames, ~20 dB speech noise reduction, ~8% CPU).
- **WhisperProcessor**: Embedded `whisper.cpp` (TINY/BASE/SMALL/MEDIUM/LARGE), auto-resampling to 16 kHz float mono, TXT/SRT/VTT/JSON outputs with word-level timestamps, buffer reuse, RTF timing, and 5 adaptive VAD sensitivity presets.
- **AudioConverter / SubtitleGenerator / SignalGenerator**: Linear resampling, int16↔float & stereo→mono conversion, SRT/VTT timestamp formatting, and sine/silence/noise test generators.

</details>

### Test Coverage

- **296 C++ unit tests + 155 Python tests**, all passing.
- CI matrix covers **Linux / macOS / Windows × Python 3.10–3.14**.

---

## Contributing & Support

Contributions are welcome! See [CONTRIBUTING.md](CONTRIBUTING.md) and [CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md).

- 📖 **Docs**: [docs/](docs/)
- 💬 **Discussions**: [GitHub Discussions](https://github.com/chicogong/ffvoice-engine/discussions)
- 🐛 **Issues**: [GitHub Issues](https://github.com/chicogong/ffvoice-engine/issues)
- 🌐 **Author / Contact**: [chico.aimake.cc](https://chico.aimake.cc)

---

## License & Acknowledgments

Released under the [MIT License](LICENSE). Built on top of [FFmpeg](https://ffmpeg.org/), [PortAudio](http://www.portaudio.com/), [FLAC](https://xiph.org/flac/), [whisper.cpp](https://github.com/ggerganov/whisper.cpp), [RNNoise](https://github.com/xiph/rnnoise), [sherpa-onnx](https://github.com/k2-fsa/sherpa-onnx), and [Google Test](https://github.com/google/googletest).

---

## Star History

[![Star History Chart](https://api.star-history.com/svg?repos=chicogong/ffvoice-engine&type=Date)](https://star-history.com/#chicogong/ffvoice-engine&Date)
