"""Associate the new skyline candidates with the legacy near-camera sets."""

import numpy as np


def index(here, s):
    with (s / "sight.bin").open("rb") as f:
        header = np.fromfile(f, "u4", 5)
        f.seek(32 * int(header[4]), 1)
        start = np.fromfile(f, "u4", int(header[1]) + 1)
        front = np.fromfile(f, "u4", int(header[3]))
        assert start[-1] == len(front)
    with (s / "wide.bin").open("rb") as f:
        h = np.fromfile(f, "u4", 4)
        f.seek((int(h[1]) - int(header[1])) * 16, 1)
        span = np.fromfile(f, "u4", int(h[1]) + 1)
        wide = np.fromfile(f, "u2", int(h[2]))
        assert span[-1] == len(wide)
    with (here / "square30.bin").open("rb") as f:
        offset = np.fromfile(f, "u4", len(span))
        ids = np.fromfile(f, "u2")
        assert len(ids) == offset[-1] and ids.max() < h[3] and offset[0] == 0
    flags = np.zeros(len(ids), "u2")
    for j in range(len(span) - 1):
        row = slice(offset[j], offset[j + 1])
        keys = ids[row]
        assert len(np.unique(keys)) == len(keys)
        flags[row] = np.isin(keys, wide[span[j] : span[j + 1]])
        if j + 1 < len(start):
            flags[row] += 2 * np.isin(keys, front[start[j] : start[j + 1]]).astype("u2")
    (s / "olympic30.bin").write_bytes(offset.tobytes() + ids.tobytes() + flags.tobytes())
    print("entries", len(ids), "near overlaps", np.bincount(flags))
