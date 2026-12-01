"""Writing a file in place when another program holds it for a moment.

On Windows, OneDrive opens a file to upload it right after it changes, and Windows Defender or the search indexer
open new files to read them. While one of them holds the file, replacing or deleting it is refused with
`PermissionError` (WinError 5, access denied, or 32, in use by another process). In a OneDrive folder that can
also happen because OneDrive marked the file read-only. These refusals pass within seconds, so a write is tried
again with growing waits before it gives up.
"""

from __future__ import annotations

import errno
import os
import stat
import time
from pathlib import Path
from typing import Callable

# About 15 seconds in all: OneDrive and Defender let go of a file well within that.
RETRY_DELAYS = (0.05, 0.1, 0.25, 0.5, 1.0, 1.5, 2.0, 3.0, 3.0, 3.5)

_HELD = {5, 32, 33}  # ERROR_ACCESS_DENIED, ERROR_SHARING_VIOLATION, ERROR_LOCK_VIOLATION


class FileHeld(OSError):
    """A file stayed held by another program through every try. `pending` is the temporary file that holds the
    text that couldn't be put in place (kept so nothing is lost), or None."""

    def __init__(self, path: Path, error: OSError, pending: Path | None):
        where = f"; the new text is kept in {pending}" if pending else ""
        super().__init__(f"{path}: another program (OneDrive, an antivirus scanner) kept the file locked: "
                         f"{error}{where}")
        self.path = path
        self.error = error
        self.pending = pending


def held(e: OSError) -> bool:
    """Whether an error is one that passes once another program lets go of the file."""
    return isinstance(e, PermissionError) or getattr(e, "winerror", None) in _HELD or \
        e.errno in (errno.EACCES, errno.EBUSY, errno.EPERM)


def _writable(path: Path) -> None:
    """Clears the read-only flag OneDrive can set, so the file can be replaced."""
    try:
        mode = os.stat(path).st_mode
        if not mode & stat.S_IWRITE:
            os.chmod(path, mode | stat.S_IWRITE)
    except OSError:
        pass


def write_text(path: Path, text: str, *, delays: tuple[float, ...] = RETRY_DELAYS,
               sleep: Callable[[float], None] = time.sleep,
               replace: Callable[[Path, Path], None] = os.replace) -> None:
    """Writes `text` to `path` as UTF-8 with LF line ends: into `<name>.tmp` next to it, then moved over it, so a
    reader never sees half a file. A write or move refused because another program holds a file is tried again
    after each of `delays`. When the move is still refused, the text is written into `path` itself (another
    program can hold a file against being replaced but still let it be written). When that fails too, it raises
    `FileHeld` and leaves the `.tmp` file, which holds the new text."""
    path = Path(path)
    tmp = path.with_name(path.name + ".tmp")
    data = text.encode("utf-8")
    last: OSError | None = None
    wrote = False
    for wait in (0.0, *delays):
        if wait:
            sleep(wait)
        try:
            if not wrote:
                _writable(tmp)
                tmp.write_bytes(data)
                wrote = True
            _writable(path)
            replace(tmp, path)
            return
        except OSError as e:
            if not held(e):
                raise
            last = e
    # Held against being replaced through every try: write into the file itself.
    for wait in (0.0, *delays[-2:]):
        if wait:
            sleep(wait)
        try:
            _writable(path)
            with open(path, "wb") as f:
                f.write(data)
            if wrote:
                try:
                    os.remove(tmp)
                except OSError:
                    pass
            return
        except OSError as e:
            if not held(e):
                raise
            last = e
    raise FileHeld(path, last, tmp if wrote else None)
