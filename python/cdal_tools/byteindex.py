"""An index of the 4-byte windows in an image's code, so a byte pattern is found without scanning all the code.

A resolve runs thousands of byte patterns over the same image. Each one that no longer matches used to scan all
the code with a regex (about 0.3 seconds each on a 327 MB exe; on 1.0.0.3840, 2.06.00, the whole resolve took
about 85 minutes). The index sorts the 4-byte windows once (with numpy). A pattern then looks up the rarest run
of 4 fixed bytes it has and checks the whole pattern only where that run occurs, in address order, so the
matches and their order are exactly what the scan finds.

A writable code section (RWX, IMAGE_SCN_MEM_WRITE; the protector's on the game, 197 MB on 1.0.0.3840 of which
.pdata's functions cover 10 MB) is indexed only where .pdata says functions are. Its other bytes are not indexed:
there, a pattern's anchor runs are looked up directly (`gap_positions`, one numpy pass per run, or one pass for
all the runs a resolve needs with `prefetch_keys`), so a match there is still found. On 1.0.0.3840 that cuts
the indexed bytes from about 290 MB to about 100 MB and the index's memory about 3 times.

Repair suggestions (`cdal patch-analyze`) check thousands of new patterns one at a time, so each new anchor run
cost one pass over those unindexed bytes (about 0.25 s on 1.0.0.3840's 187 MB, most of an hour in all).
`index_gaps()` sorts the unindexed window starts by their low 16 bits once (4 bytes a window, about 750 MB
there, built in chunks), so `gap_positions` reads one bucket instead. It gives the same positions in the same
order; resolve doesn't use it.

Patterns without 4 fixed bytes in a row, ranges the index doesn't cover and Pythons without numpy use the scan.
"""

from __future__ import annotations

from bisect import bisect_left

try:
    import numpy as np
except ImportError:  # the tests and the SDK's tools also run without numpy
    np = None

ANCHOR = 4
CACHE_MAX = 2048  # patterns whose candidates are kept (suggest checks many new patterns, each once)


def _merge(ranges, length: int) -> list[tuple[int, int]]:
    out: list[list[int]] = []
    for s, e in sorted((max(0, s), min(e, length)) for s, e in ranges):
        if e <= s:
            continue
        if out and s <= out[-1][1]:
            out[-1][1] = max(out[-1][1], e)
        else:
            out.append([s, e])
    return [(s, e) for s, e in out]


def _windows(data: bytes, start: int, n: int):
    """The n 4-byte windows from data[start], unaligned, read in place, as little-endian u32s."""
    return np.ndarray(shape=(n,), dtype="<u4", buffer=data, offset=start, strides=(1,))


class ByteIndex:
    """`ranges` are indexed; `gaps` are scanned ranges left out of the index (see the module's docstring)."""

    def __init__(self, data: bytes, ranges: list[tuple[int, int]], gaps: list[tuple[int, int]] = ()):
        self.data = data
        self.ranges = [(s, e) for s, e in _merge(ranges, len(data)) if e - s >= ANCHOR]
        self.spans = _merge(list(self.ranges) + list(gaps), len(data))
        parts = []
        for s, e in self.ranges:
            n = e - s - ANCHOR + 1
            # The window as a u32 in the high half of a u64, its address in the low half: one plain sort then
            # orders by window and, within a window, by address (a stable argsort of the u32s took longer).
            part = _windows(data, s, n).astype(np.uint64) << np.uint64(32)
            part |= np.arange(s, s + n, dtype=np.uint64)
            parts.append(part)
            del part
        both = np.concatenate(parts) if parts else np.zeros(0, np.uint64)
        del parts
        both.sort()
        self.keys = (both >> np.uint64(32)).astype(np.uint32)
        self.where = (both & np.uint64(0xFFFFFFFF)).astype(np.uint32)
        del both
        # Window starts that are not in the index: every span less the indexed ranges' windows. A window that
        # starts in the last 3 bytes of an indexed range (and runs into a gap) is one of them.
        self.unindexed: list[tuple[int, int]] = []
        for lo, hi in self.spans:
            pos, last = lo, hi - ANCHOR + 1
            for s, e in self.ranges:
                ws, we = s, e - ANCHOR + 1
                if we <= lo or ws >= last:
                    continue
                if ws > pos:
                    self.unindexed.append((pos, min(ws, last)))
                pos = max(pos, we)
            if pos < last:
                self.unindexed.append((pos, last))
        self._cache: dict[tuple, tuple[list[int], list[tuple[int, int]]] | None] = {}
        self._gap: dict[int, object] = {}
        self._gap_pos = None   # index_gaps(): unindexed window starts, grouped by their low 16 bits
        self._gap_off = None   # bucket b is _gap_pos[_gap_off[b]:_gap_off[b + 1]], ascending

    def index_gaps(self, chunk: int = 1 << 24) -> None:
        """Groups every unindexed window start by the window's low 16 bits, in address order within a group (a
        counting sort, chunk by chunk, so no full-size temporary is made)."""
        if self._gap_pos is not None or not self.unindexed:
            return
        counts = np.zeros(1 << 16, dtype=np.int64)
        for a, b in self.unindexed:
            for c in range(a, b, chunk):
                n = min(chunk, b - c)
                counts += np.bincount((_windows(self.data, c, n) & np.uint32(0xFFFF)).astype(np.int64),
                                      minlength=1 << 16)
        off = np.zeros((1 << 16) + 1, dtype=np.int64)
        np.cumsum(counts, out=off[1:])
        out = np.empty(int(off[-1]), dtype=np.uint32)
        fill = off[:-1].copy()
        for a, b in self.unindexed:
            for c in range(a, b, chunk):
                n = min(chunk, b - c)
                low = (_windows(self.data, c, n) & np.uint32(0xFFFF)).astype(np.uint16)
                order = np.argsort(low, kind="stable")  # by bucket, and by address within one
                sb = low[order].astype(np.int64)
                first = np.searchsorted(sb, sb, "left")
                dest = fill[sb] + (np.arange(n, dtype=np.int64) - first)
                out[dest] = order.astype(np.uint32) + np.uint32(c)
                fill += np.bincount(sb, minlength=1 << 16)
                del low, order, sb, first, dest
        self._gap_pos, self._gap_off = out, off
        self._gap.clear()

    @property
    def indexed_bytes(self) -> int:
        return sum(e - s for s, e in self.ranges)

    def covers(self, start: int, end: int) -> bool:
        return any(s <= start and end <= e for s, e in self.spans)

    def _count(self, key: int) -> tuple[int, int]:
        # The key must be a uint32 like the array: a Python int makes numpy convert all the keys to int64 on
        # every call (half a second each on a 327 MB exe).
        k = np.uint32(key)
        return int(np.searchsorted(self.keys, k, "left")), int(np.searchsorted(self.keys, k, "right"))

    def plan(self, tokens: tuple[int | None, ...]):
        """(starts the index gives, in address order; the runs (offset, key) it used), or None without 4 fixed
        bytes in a row. A match whose used runs are all indexed windows is among the starts; any other has one
        of those runs at an unindexed window (gap_positions)."""
        if tokens in self._cache:
            return self._cache[tokens]
        runs = []
        for i in range(len(tokens) - ANCHOR + 1):
            run = tokens[i:i + ANCHOR]
            if any(t is None for t in run):
                continue
            key = int.from_bytes(bytes(run), "little")
            lo, hi = self._count(key)
            runs.append((hi - lo, i, key, lo, hi))
            if hi == lo:
                break
        if not runs:
            out = None
        else:
            # The rarest run gives the candidates; when it is common (a prologue, `48 89 F1 E8`), the next
            # rarest runs at their own offsets narrow them down before any is checked byte by byte.
            runs.sort()
            starts = None
            used = []
            for k, (count, i, key, lo, hi) in enumerate(runs[:4]):
                if k and (starts is None or len(starts) <= 64):
                    break
                s = self.where[lo:hi].astype(np.int64) - i
                starts = s if starts is None else np.intersect1d(starts, s, assume_unique=True)
                used.append((i, key))
            out = (starts[starts >= 0].tolist(), used)
        if len(self._cache) >= CACHE_MAX:
            self._cache.pop(next(iter(self._cache)))
        self._cache[tokens] = out
        return out

    def candidates(self, tokens: tuple[int | None, ...]) -> list[int] | None:
        """Where the pattern could start, in address order; None without 4 fixed bytes in a row."""
        plan = self.plan(tokens)
        if plan is None:
            return None
        starts, used = plan
        if not self.unindexed:
            return starts
        extra = set(starts)
        for i, key in used:
            extra.update((self.gap_positions(key) - i).tolist())
        return sorted(s for s in extra if s >= 0)

    def gap_positions(self, key: int):
        """Every unindexed window start whose 4 bytes are `key`, ascending (an int64 array)."""
        found = self._gap.get(key)
        if found is None and self._gap_pos is not None:
            b = key & 0xFFFF
            pos = self._gap_pos[self._gap_off[b]:self._gap_off[b + 1]]
            vals = _windows(self.data, 0, len(self.data) - ANCHOR + 1)[pos]
            found = pos[vals == np.uint32(key)].astype(np.int64)
            self._gap[key] = found
        if found is None:
            k = np.uint32(key)
            found = np.concatenate([np.flatnonzero(_windows(self.data, a, b - a) == k).astype(np.int64) + a
                                    for a, b in self.unindexed]) if self.unindexed else np.zeros(0, np.int64)
            self._gap[key] = found
        return found

    def prefetch_keys(self, keys) -> None:
        """gap_positions for many keys in one pass over the unindexed windows."""
        if self._gap_pos is not None:
            return  # gap_positions reads one bucket of index_gaps() for any key
        want = np.array(sorted({k for k in keys if k not in self._gap}), dtype=np.uint32)
        if not len(want) or not self.unindexed:
            for k in want.tolist():
                self._gap[k] = np.zeros(0, np.int64)
            return
        low = np.zeros(1 << 16, dtype=bool)
        low[want & np.uint32(0xFFFF)] = True
        pos_parts, key_parts = [], []
        chunk = 1 << 25
        for a, b in self.unindexed:
            for c in range(a, b, chunk):
                n = min(chunk, b - c)
                w = _windows(self.data, c, n)
                hit = np.flatnonzero(low[w & np.uint32(0xFFFF)])
                if not len(hit):
                    continue
                v = w[hit]
                j = np.minimum(np.searchsorted(want, v), len(want) - 1)
                ok = want[j] == v
                pos_parts.append(hit[ok].astype(np.int64) + c)
                key_parts.append(v[ok])
        pos = np.concatenate(pos_parts) if pos_parts else np.zeros(0, np.int64)
        kv = np.concatenate(key_parts) if key_parts else np.zeros(0, np.uint32)
        order = np.argsort(kv, kind="stable")  # by key, and by address within a key
        pos, kv = pos[order], kv[order]
        bounds = np.searchsorted(kv, want, "left"), np.searchsorted(kv, want, "right")
        for k, lo, hi in zip(want.tolist(), bounds[0].tolist(), bounds[1].tolist()):
            self._gap[k] = pos[lo:hi]

    def iter_matches(self, tokens, rx, start: int, end: int):
        """Every match in data[start:end] as the scan finds them, or None when the index can't answer."""
        if not self.covers(start, end):
            return None
        cand = self.candidates(tokens)
        if cand is None:
            return None
        return self._iter(cand, rx, start, end, len(tokens))

    def _iter(self, cand, rx, start, end, n):
        for k in range(bisect_left(cand, start), len(cand)):
            s = cand[k]
            if s + n > end:
                return
            if rx.match(self.data, s, end):
                yield s


_active: list[ByteIndex] = []  # one per image; repair suggestions index the old and the new build


def plan_ranges(img) -> tuple[list[tuple[int, int]], list[tuple[int, int]]]:
    """(indexed ranges, gaps) for an image: every scanned section, except that a writable one is indexed only
    where .pdata's functions are (all of it when .pdata has none there)."""
    funcs = None
    ranges, gaps = [], []
    sections = img.scan_sections() if img.sections else []
    if not sections:
        return img.scan_ranges(), []
    for s in sections:
        lo, hi = s.rva, min(s.rva + s.size, len(img.data))
        if not s.writable:
            ranges.append((lo, hi))
            continue
        if funcs is None:
            funcs = _merge(img.function_ranges(), len(img.data))
        inside = [(max(b, lo), min(e, hi)) for b, e in funcs if b < hi and e > lo]
        if not inside:
            ranges.append((lo, hi))
            continue
        ranges += inside
        pos = lo
        for b, e in inside:
            if b > pos:
                gaps.append((pos, b))
            pos = max(pos, e)
        if pos < hi:
            gaps.append((pos, hi))
    return ranges, gaps


def use(img) -> ByteIndex | None:
    """Builds the index for this image's code and makes Pattern use it for that image, until clear()."""
    if np is None:
        return None
    found = active_for(img.data)
    if found is None:
        ranges, gaps = plan_ranges(img)
        found = ByteIndex(img.data, ranges, gaps)
        _active.append(found)
    return found


def active_for(data: bytes) -> ByteIndex | None:
    return next((x for x in _active if x.data is data), None)


def release(index: ByteIndex) -> None:
    """Stops using one index (and frees it once nothing else holds it)."""
    if index in _active:
        _active.remove(index)


def clear() -> None:
    _active.clear()
