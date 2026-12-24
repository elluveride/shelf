"""Pictures the user attached to a question (Finder > Ask Jarvis, a screenshot's thumbnail > Ask Jarvis).

The file itself never leaves the computer: `shelf-jarvis --picture FILE` decodes it in a process of its own and prints a
new PNG or JPEG, at most 1568 pixels on the long side (what the model looks at anyway), upright, without the original's
metadata (place, camera, owner). No helper, a broken file or a huge one: the question goes without the picture and says so.

This only runs for files in an AskWithFiles call, i.e. after the user pressed Return or Send with them attached.
"""
import base64
import os
import shutil
import subprocess
from pathlib import Path

HELPER = "shelf-jarvis"
TIMEOUT = 20               # seconds for one picture
MAX_FILE = 200_000_000
MAX_PICTURE = 3_700_000    # bytes; base64 makes it 4.9 MB, the Messages API's limit is 5
MAX_MEMORY = 3 << 30      # of the helper's address space
MAX_PICTURES = 8           # per question


def looks_like_picture(head: bytes) -> bool:
    """By content: a name can lie. SVG is text and goes along as such."""
    return (head.startswith((b"\x89PNG\r\n\x1a\n", b"\xff\xd8\xff", b"GIF87a", b"GIF89a", b"II*\0", b"MM\0*", b"\xff\x0a",
                             b"\0\0\0\x0cJXL ")) or (head[:4] == b"RIFF" and head[8:12] == b"WEBP")
            or (head[:2] == b"BM" and head[6:10] == b"\0\0\0\0")
            or (head[4:8] == b"ftyp" and head[8:12] in (b"heic", b"heix", b"hevc", b"mif1", b"msf1", b"avif", b"avis")))


def helper() -> str | None:
    return os.environ.get("SHELF_JARVIS_PICTURE_HELPER") or shutil.which(HELPER)


def load(path: Path) -> dict | None:
    """The API's image block for this file, or None."""
    exe = helper()
    try:
        if exe is None or path.stat().st_size > MAX_FILE:
            return None
        # decoders for unusual kinds have bugs of their own: bounded memory as well as time (prlimit, not preexec_fn: this
        # runs in a thread of the daemon)
        p = subprocess.run(["prlimit", f"--as={MAX_MEMORY}", "--core=0", "--", exe, "--picture", str(path)],
                           stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                           stderr=subprocess.DEVNULL, timeout=TIMEOUT, check=False)
    except (OSError, subprocess.TimeoutExpired):
        return None
    data = p.stdout
    kind = "image/png" if data[:8] == b"\x89PNG\r\n\x1a\n" else "image/jpeg" if data[:3] == b"\xff\xd8\xff" else ""
    if p.returncode != 0 or not kind or len(data) > MAX_PICTURE:
        return None
    return {"type": "image", "source": {"type": "base64", "media_type": kind, "data": base64.b64encode(data).decode()}}


def of(messages: list) -> list:
    """The picture blocks in these messages."""
    return [b for m in messages if isinstance(m["content"], list) for b in m["content"]
            if isinstance(b, dict) and b.get("type") == "image"]


def without(messages: list) -> list:
    """The messages as they are kept on disk: a line where each picture was."""
    out = []
    for m in messages:
        content = m["content"]
        if isinstance(content, list) and any(isinstance(b, dict) and b.get("type") == "image" for b in content):
            content = [{"type": "text", "text": "[A picture was attached here. It isn't kept.]"}
                       if isinstance(b, dict) and b.get("type") == "image" else b for b in content]
            m = dict(m, content=content)
        out.append(m)
    return out
