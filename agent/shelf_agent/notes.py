"""Notes: plain text files in the user's own folder, ~/Documents/Notes (or wherever the desktop's Documents folder is), so any app can open
them and nothing is lost without Jarvis. A note is called by its file name; one without an ending means the .txt.

Nothing here overwrites a file: a new note takes a free name, appending only adds at the end, and Undo takes back exactly what was
written, and only while nobody changed the file since. Only plain files directly in the folder count, never links that lead elsewhere.
"""
import os
import re
import stat
from pathlib import Path

ENDINGS = (".txt", ".md")
NAME_LIMIT = 80
SIZE_LIMIT = 5_000_000   # what Jarvis adds to; nobody writes notes like that


def folder(home: Path) -> Path:
    """From the user's own user-dirs.dirs, as xdg-user-dir has it."""
    docs = home / "Documents"
    try:
        m = re.search(r'^XDG_DOCUMENTS_DIR="(.*)"\s*$', (home / ".config/user-dirs.dirs").read_text(), re.M)
        if m:
            docs = Path(m.group(1).replace("$HOME", str(home)))
    except (OSError, UnicodeDecodeError):
        pass
    return (docs if docs.is_absolute() else home / "Documents") / "Notes"


def file_name(title: str) -> str:
    """A title as a file name: no folders, nothing hidden."""
    name = " ".join(re.sub(r"[/\\\x00-\x1f\x7f]", " ", str(title)).split()).lstrip(". ")
    if name.lower().endswith(ENDINGS):
        name = name.rsplit(".", 1)[0]
    name = name[:NAME_LIMIT]
    while len(name.encode()) > 200:   # a file system counts bytes
        name = name[:-1]
    return name.strip()


class Notes:
    def __init__(self, home: Path):
        self.home = Path(home)

    @property
    def folder(self) -> Path:
        return folder(self.home)

    def list(self) -> list[dict]:
        """The latest first: {name, path, modified, bytes}"""
        out = []
        try:
            entries = list(os.scandir(self.folder))
        except OSError:
            return []
        for e in entries:
            try:
                if e.name.startswith(".") or not e.name.lower().endswith(ENDINGS) or not e.is_file(follow_symlinks=False):
                    continue
                st = e.stat(follow_symlinks=False)
            except OSError:
                continue
            out.append({"name": e.name, "path": e.path, "modified": st.st_mtime, "bytes": st.st_size})
        return sorted(out, key=lambda n: (-n["modified"], n["name"]))

    def find(self, name) -> Path | None:
        """The note of exactly this name, or None. Never a path the model made up: no folders, no links."""
        name = str(name or "").strip()
        if not name or "/" in name or "\0" in name or name.startswith("."):
            return None
        p = self.folder / (name if name.lower().endswith(ENDINGS) else name + ".txt")
        try:
            return p if stat.S_ISREG(os.lstat(p).st_mode) else None
        except (OSError, ValueError):
            return None

    @staticmethod
    def _open(p: Path, flags: int) -> int:
        return os.open(p, flags | os.O_NOFOLLOW | os.O_CLOEXEC, 0o644)

    def read(self, p: Path, limit: int = SIZE_LIMIT + 1) -> bytes:
        with os.fdopen(self._open(p, os.O_RDONLY), "rb") as f:
            return f.read(limit)

    def add(self, title: str, text: str) -> tuple[Path, bytes]:
        """A new file, beside whatever has the name already ("Lab 2.txt")."""
        base, data = file_name(title), _bytes(text)
        if not base:
            raise ValueError("the note needs a title")
        self.folder.mkdir(parents=True, exist_ok=True)
        for n in range(1, 1000):
            p = self.folder / (f"{base}.txt" if n == 1 else f"{base} {n}.txt")
            try:
                fd = self._open(p, os.O_WRONLY | os.O_CREAT | os.O_EXCL)
            except FileExistsError:
                continue
            try:
                _write(fd, data)
            except OSError:
                os.unlink(p)   # a full disk: no half note
                raise
            finally:
                os.close(fd)
            return p, data
        raise ValueError(f"there are too many notes called {base!r}")

    def append(self, p: Path, text: str) -> tuple[bytes, bytes]:
        """(what was there, what is there now)"""
        before = self.read(p)
        if len(before) > SIZE_LIMIT:
            raise ValueError("that note is too long to add to")
        try:
            before.decode("utf-8")
        except UnicodeDecodeError:
            raise ValueError("that note isn't plain UTF-8 text") from None
        more = _bytes(text)
        if before and not before.endswith(b"\n"):
            more = b"\n" + more
        fd = self._open(p, os.O_WRONLY | os.O_APPEND)
        try:
            _write(fd, more)
        except OSError:
            os.ftruncate(fd, len(before))
            raise
        finally:
            os.close(fd)
        return before, before + more

    def take_back_add(self, p: Path, written: bytes):
        self._unchanged(p, written)
        os.unlink(p)

    def take_back_append(self, p: Path, before: bytes, after: bytes):
        self._unchanged(p, after)
        fd = self._open(p, os.O_WRONLY)
        try:
            os.ftruncate(fd, len(before))
        finally:
            os.close(fd)

    def _unchanged(self, p: Path, data: bytes):
        try:
            same = self.read(p, len(data) + 1) == data
        except OSError:
            raise OSError("the note is gone") from None
        if not same:
            raise OSError("the note was changed since")


def _bytes(text: str) -> bytes:
    text = str(text or "").replace("\0", "").rstrip("\n")
    return (text + "\n").encode("utf-8", "replace") if text else b""


def _write(fd: int, data: bytes):
    while data:
        data = data[os.write(fd, data):]
    os.fsync(fd)
