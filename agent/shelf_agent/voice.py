"""Voice (IDEA.md 7.2): push-to-talk recording, local speech-to-text and text-to-speech, all pluggable.

Nothing here is bundled: each backend is detected at use time, and the status says plainly what's missing.

    record   agent.json voice.recordCommand, else pw-record (PipeWire), parecord or arecord; 16 kHz mono WAV
    STT      voice.sttCommand (stdout = transcript), else whisper.cpp's `whisper-cli` + a ggml model
             (voice.whisperModel, or ~/.local/share/shelf/agent/whisper/*.bin, /usr/share/whisper.cpp/models/*.bin)
    TTS      voice.ttsCommand (text on stdin; plays it), else `piper` + a voice (voice.piperVoice, or
             ~/.local/share/shelf/agent/piper/*.onnx) piped into pw-play / aplay

Commands are argv templates split with shlex; `{wav}` is replaced by the recording's path (appended if absent).
Spoken answers go sentence by sentence while the text streams (Speaker.feed / flush).
"""
import asyncio
import os
import re
import shlex
import shutil
import signal
import tempfile
from dataclasses import dataclass
from pathlib import Path

WHISPER_BINARIES = ("whisper-cli", "whisper-cpp", "whisper.cpp", "whisper")
STT_HINT = ("Voice needs whisper.cpp: install it (yay -S whisper.cpp, or build github.com/ggml-org/whisper.cpp) "
            "and put a model such as ggml-base.en.bin in ~/.local/share/shelf/agent/whisper/.")
STT_MODEL_HINT = ("whisper.cpp is installed but has no model: download ggml-base.en.bin "
                  "(huggingface.co/ggerganov/whisper.cpp) into ~/.local/share/shelf/agent/whisper/.")
RECORD_HINT = "Voice needs a recorder: PipeWire's pw-record (pipewire package) or arecord."
TTS_HINT = ("Spoken answers need Piper: install piper-tts and a voice (.onnx + .json, e.g. en_GB-alan-medium) in "
            "~/.local/share/shelf/agent/piper/.")
MAX_RECORD_SECONDS = 60
STT_TIMEOUT = 120


def _data_home() -> Path:
    return Path(os.environ.get("XDG_DATA_HOME") or Path.home() / ".local/share")


def _template(cmd, wav: str | None = None) -> list[str]:
    argv = shlex.split(cmd) if isinstance(cmd, str) else [str(a) for a in cmd]
    if wav is None:
        return argv
    if any("{wav}" in a for a in argv):
        return [a.replace("{wav}", wav) for a in argv]
    return argv + [wav]


def _first_file(dirs, pattern) -> str:
    for d in dirs:
        d = Path(os.path.expanduser(str(d)))
        if d.is_dir():
            hits = sorted(d.glob(pattern))
            if hits:
                return str(hits[0])
    return ""


@dataclass
class Backends:
    record: list | None
    stt: list | None          # template with {wav}
    tts: list | None          # argv run with the sentence on stdin
    stt_name: str = ""
    tts_name: str = ""
    record_name: str = ""
    stt_hint: str = ""
    tts_hint: str = ""

    def status(self) -> dict:
        ok = bool(self.record and self.stt)
        hint = "" if ok else (self.stt_hint if not self.stt else RECORD_HINT)
        return {"available": ok, "stt": self.stt_name, "tts": self.tts_name, "recorder": self.record_name,
                "hint": hint, "ttsHint": "" if self.tts else self.tts_hint, "speaks": bool(self.tts)}


def detect(voice: dict | None, which=shutil.which) -> Backends:
    v = voice if isinstance(voice, dict) else {}
    # recorder
    rec, rec_name = None, ""
    if v.get("recordCommand"):
        rec, rec_name = _template(v["recordCommand"]), "custom"
    elif which("pw-record"):
        rec, rec_name = ["pw-record", "--rate", "16000", "--channels", "1", "--format", "s16", "{wav}"], "pw-record"
    elif which("parecord"):
        rec, rec_name = ["parecord", "--rate=16000", "--channels=1", "--format=s16le", "--file-format=wav", "{wav}"], "parecord"
    elif which("arecord"):
        rec, rec_name = ["arecord", "-q", "-r", "16000", "-c", "1", "-f", "S16_LE", "{wav}"], "arecord"
    # speech-to-text
    stt, stt_name, stt_hint = None, "", STT_HINT
    if v.get("sttCommand"):
        stt, stt_name = _template(v["sttCommand"]), "custom"
    else:
        exe = next((b for b in WHISPER_BINARIES if which(b)), None)
        if exe:
            model = os.path.expanduser(str(v.get("whisperModel") or "")) or _first_file(
                [_data_home() / "shelf/agent/whisper", "/usr/share/whisper.cpp/models", "/usr/share/whisper.cpp"],
                "ggml-*.bin")
            if model and Path(model).is_file():
                stt = [exe, "-m", model, "-f", "{wav}", "-nt", "-np", "-l", str(v.get("language") or "auto")]
                stt_name = "whisper.cpp"
            else:
                stt_hint = STT_MODEL_HINT
    # text-to-speech
    tts, tts_name = None, ""
    if v.get("ttsCommand"):
        tts, tts_name = _template(v["ttsCommand"]), "custom"
    elif which("piper") or which("piper-tts"):
        exe = "piper" if which("piper") else "piper-tts"
        voice_model = os.path.expanduser(str(v.get("piperVoice") or "")) or _first_file(
            [_data_home() / "shelf/agent/piper", "/usr/share/piper-voices"], "*.onnx")
        player = "pw-play --rate 22050 --channels 1 --format s16 -" if which("pw-play") else (
            "aplay -q -r 22050 -c 1 -f S16_LE -" if which("aplay") else "")
        if voice_model and player:
            tts = ["bash", "-c", f"{shlex.quote(exe)} -m {shlex.quote(voice_model)} --output-raw 2>/dev/null | {player}"]
            tts_name = "piper"
    return Backends(rec, stt, tts, stt_name, tts_name, rec_name, stt_hint, TTS_HINT)


def clean_transcript(text: str) -> str:
    """whisper.cpp prints [BLANK_AUDIO], (music) and timestamps for silence/noise; keep the words."""
    t = re.sub(r"\[[^\]]*\]|\([^)]*\)", " ", text)
    t = re.sub(r"<\|[^|]*\|>", " ", t)
    return " ".join(t.split()).strip()


class Recorder:
    def __init__(self, backends: Backends):
        self.backends = backends
        self.proc: asyncio.subprocess.Process | None = None
        self.dir = None
        self.wav = ""

    async def start(self):
        if not self.backends.record:
            raise RuntimeError(RECORD_HINT)
        self.dir = tempfile.TemporaryDirectory(prefix="jarvis-voice-")
        self.wav = str(Path(self.dir.name) / "input.wav")
        argv = _template(self.backends.record, self.wav)
        exe = shutil.which(argv[0]) or argv[0]
        self.proc = await asyncio.create_subprocess_exec(exe, *argv[1:], stdin=asyncio.subprocess.DEVNULL,
                                                         stdout=asyncio.subprocess.DEVNULL,
                                                         stderr=asyncio.subprocess.PIPE, start_new_session=True)

    async def stop(self) -> str:
        p, self.proc = self.proc, None
        if p and p.returncode is None:
            try:
                os.killpg(p.pid, signal.SIGINT)   # pw-record/arecord finish the WAV header on SIGINT
            except OSError:
                pass
            try:
                await asyncio.wait_for(p.wait(), 3)
            except asyncio.TimeoutError:
                try:
                    os.killpg(p.pid, 9)
                except OSError:
                    pass
        return self.wav

    def cleanup(self):
        if self.dir:
            self.dir.cleanup()
            self.dir = None


async def transcribe(backends: Backends, wav: str) -> str:
    if not backends.stt:
        raise RuntimeError(backends.stt_hint or STT_HINT)
    argv = _template(backends.stt, wav)
    exe = shutil.which(argv[0]) or argv[0]
    p = await asyncio.create_subprocess_exec(exe, *argv[1:], stdin=asyncio.subprocess.DEVNULL,
                                             stdout=asyncio.subprocess.PIPE, stderr=asyncio.subprocess.PIPE,
                                             start_new_session=True)
    try:
        out, err = await asyncio.wait_for(p.communicate(), STT_TIMEOUT)
    except asyncio.TimeoutError:
        os.killpg(p.pid, 9)
        raise RuntimeError("speech recognition took too long")
    if p.returncode != 0:
        raise RuntimeError(f"speech recognition failed: {err.decode(errors='replace').strip()[-200:]}")
    return clean_transcript(out.decode(errors="replace"))


SENTENCE_END = re.compile(r"(.+?[.!?…:])(\s+|$)", re.S)


class Speaker:
    """Speaks streamed text sentence by sentence (TTS runs one sentence at a time, in order)."""

    def __init__(self, backends: Backends):
        self.backends = backends
        self.buf = ""
        self.queue: asyncio.Queue = asyncio.Queue()
        self.task: asyncio.Task | None = None
        self.spoken: list[str] = []

    def feed(self, text: str):
        if not self.backends.tts:
            return
        self.buf += text
        while True:
            m = SENTENCE_END.match(self.buf)
            if not m or not m.group(2):   # wait for the space after the full stop (or flush() at the end)
                break
            self._say(m.group(1))
            self.buf = self.buf[m.end():]

    def flush(self):
        if self.buf.strip():
            self._say(self.buf)
        self.buf = ""

    def _say(self, sentence: str):
        s = _speakable(sentence)
        if not s:
            return
        self.queue.put_nowait(s)
        if not self.task or self.task.done():
            self.task = asyncio.ensure_future(self._worker())

    async def _worker(self):
        while not self.queue.empty():
            s = self.queue.get_nowait()
            argv = list(self.backends.tts)
            exe = shutil.which(argv[0]) or argv[0]
            try:
                p = await asyncio.create_subprocess_exec(exe, *argv[1:], stdin=asyncio.subprocess.PIPE,
                                                         stdout=asyncio.subprocess.DEVNULL,
                                                         stderr=asyncio.subprocess.DEVNULL, start_new_session=True)
                await asyncio.wait_for(p.communicate(s.encode()), 60)
                self.spoken.append(s)
            except (OSError, asyncio.TimeoutError):
                return

    def stop(self):
        self.buf = ""
        while not self.queue.empty():
            self.queue.get_nowait()
        if self.task:
            self.task.cancel()

    async def drain(self):
        if self.task:
            await asyncio.gather(self.task, return_exceptions=True)


def _speakable(s: str) -> str:
    s = re.sub(r"```.*?```", " ", s, flags=re.S)            # code isn't read aloud
    s = re.sub(r"\[([^\]]+)\]\([^)]+\)", r"\1", s)          # [text](link) -> text
    s = re.sub(r"[*_`#>]+", "", s)
    s = re.sub(r"^\s*\d+\.\s+|^\s*[-•]\s+", "", s, flags=re.M)
    return " ".join(s.split()).strip()
