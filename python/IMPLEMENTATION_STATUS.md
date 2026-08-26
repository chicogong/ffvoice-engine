# ffvoice Python Bindings — Implementation Status

**Last verified locally**: 2026-08-24

**Released package version**: v0.8.3

## Current role

The Python package exposes ffvoice's local audio pipeline to applications and AI agents: capture, WAV/FLAC, audio processing, Whisper transcription, VAD, rolling live captions, diarization, CLI/MCP helpers, and NumPy-friendly bindings. It is an integration layer around upstream engines, not a new ASR model.

## Verified in this worktree

- Python unit suite: 146 passed.
- C++ suite with Whisper enabled: 296 passed.
- Python 3.14 extension compiled and smoke-tested locally on macOS ARM64.
- `LiveCaptioner` types are represented in `_ffvoice.pyi`.
- `LiveCaptioner` accepts 8–192 kHz mono PCM, propagates the configured rate to Whisper, and exposes received/dropped sample counters.
- Audio ingestion/VAD and Whisper inference run on separate workers connected by a bounded queue.
- Queue depth/peak, inference duration, total rejected jobs, and rejected final jobs are exposed to Python.
- `cancel_current_utterance()` suppresses old-generation callbacks and resets the live VAD/input boundary; `reset()` clears stopped-session buffers, IDs, and metrics without reloading the model.

These checks are local development evidence, not proof that every published wheel or physical microphone path has passed.

## LiveCaptioner contract and limitations

- Input is `int16` mono PCM. Multi-channel input is rejected; downmix before feeding.
- Partial captions still re-transcribe the accumulated utterance. They are rolling hypotheses, not incremental decoder output.
- Slow inference no longer blocks ring/VAD ingestion, but a saturated bounded inference queue rejects jobs. Monitor input drops, inference-job drops, and final-job drops; any final-job drop is an integrity failure.
- `stop()` drains the input ring, flushes VAD, and then drains queued inference.
- Queue wait and final transcript-ready latency are observable, but real-device endpoint behavior, interruption, and long-session stability remain acceptance gates.

## Next implementation gates

1. Add a whisper.cpp abort callback so cancellation can stop already-running compute, not only suppress its result.
2. Freeze the Open Voice Agent provider wrapper around `start`, `feed`, `finish`, `cancel`, `reset`, `close`.
3. Verify WER/RTF/endpoint/drop/cancel baselines on real devices and the supported wheel matrix before v1.0 claims.

## Platform statement

Repository workflows target macOS, Linux, and Windows and Python 3.10–3.14. Current public artifact availability must be checked against the relevant release before making installation guarantees.
