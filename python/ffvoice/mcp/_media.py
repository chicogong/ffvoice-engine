"""
Media preparation helpers for the ffvoice MCP server.

WhisperASR and DiarizationPipeline consume WAV and FLAC files natively.
For other common audio/video containers (MP4, MOV, MKV, WebM, MP3, M4A,
AAC, OGG, Opus, WMA, …), this module transparently extracts a mono 16 kHz
PCM16 WAV via ``ffmpeg`` into a temporary file and removes it when done.

This module intentionally avoids importing ``mcp`` so it can be unit-tested
in isolation.
"""

from __future__ import annotations

import os
import shutil
import subprocess
import tempfile
from contextlib import contextmanager
from typing import Iterator

NATIVE_AUDIO_EXTENSIONS = frozenset({".wav", ".flac"})


def needs_transcode(path: str) -> bool:
    """Return True if *path* needs FFmpeg extraction before Whisper/Diarizer."""
    ext = os.path.splitext(path)[1].lower()
    return ext not in NATIVE_AUDIO_EXTENSIONS


@contextmanager
def prepare_audio_file(path: str, timeout: float = 300.0) -> Iterator[str]:
    """
    Yield a WAV/FLAC path readable by WhisperASR and DiarizationPipeline.

    - ``.wav`` and ``.flac`` inputs are yielded directly with zero overhead.
    - All other media formats (e.g. ``.mp4``, ``.mov``, ``.mp3``, ``.m4a``,
      ``.ogg``, ``.webm``) are extracted to a temporary 16 kHz mono PCM16
      WAV using ``ffmpeg`` and automatically deleted on exit.

    Raises:
        RuntimeError: If ``ffmpeg`` is unavailable, times out, or fails to
            decode *path*.
    """
    if not needs_transcode(path):
        yield path
        return

    ffmpeg_bin = shutil.which("ffmpeg")
    if ffmpeg_bin is None:
        ext = os.path.splitext(path)[1] or "this format"
        raise RuntimeError(
            f"Cannot decode '{ext}' media because 'ffmpeg' was not found on PATH. "
            "Install ffmpeg (e.g. 'brew install ffmpeg' or 'apt install ffmpeg') "
            "or convert the file to WAV/FLAC."
        )

    fd, tmp_wav = tempfile.mkstemp(prefix="ffvoice_mcp_", suffix=".wav")
    os.close(fd)

    cmd = [
        ffmpeg_bin,
        "-y",
        "-i",
        path,
        "-vn",
        "-ac",
        "1",
        "-ar",
        "16000",
        "-f",
        "wav",
        "-acodec",
        "pcm_s16le",
        tmp_wav,
    ]

    try:
        try:
            proc = subprocess.run(
                cmd,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.PIPE,
                text=True,
                check=False,
                timeout=timeout,
            )
        except subprocess.TimeoutExpired as exc:
            raise RuntimeError(
                f"ffmpeg timed out after {timeout}s while extracting audio from '{path}'"
            ) from exc
        except OSError as exc:
            raise RuntimeError(f"Failed to launch ffmpeg for '{path}': {exc}") from exc

        if proc.returncode != 0:
            stderr_lines = [
                line.strip() for line in (proc.stderr or "").splitlines() if line.strip()
            ]
            detail = stderr_lines[-1] if stderr_lines else f"exit code {proc.returncode}"
            raise RuntimeError(f"ffmpeg failed to extract audio from '{path}': {detail}")

        yield tmp_wav
    finally:
        try:
            os.unlink(tmp_wav)
        except FileNotFoundError:
            pass
