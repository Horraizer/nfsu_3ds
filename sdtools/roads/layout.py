"""Localize vertex fetches without changing any submitted triangle."""

import struct

import numpy as np


def batches(data, offset, count):
    return np.frombuffer(data, "<u4", count * 8, offset).reshape(-1, 8)[:, :4]


def spans(b, v):
    first = b[:, 0]
    assert (
        first[0] == 0
        and np.all(first[1:] == first[:-1] + b[:-1, 1])
        and first[-1] + b[-1, 1] == len(v)
    )
    return np.maximum.reduceat(v, first).astype("i4") - np.minimum.reduceat(v, first) + 1


def localize(here, k, *, legacy=False):
    root = here / "local"
    src = here / "worlds" / str(k)
    dst = root / "worlds" / str(k)
    dst.mkdir(exist_ok=True, parents=True)
    data = bytearray((src / "square.bin").read_bytes())
    _, path, snaps, nb, nc, calls, nv, ni = struct.unpack_from("<8I", data)
    start = 32 + path * 16 + snaps * 12
    b = batches(data, start, nb)
    origin = start + 32 * nb + 4 * (nc + calls)
    v = np.frombuffer(data, "V16", nv, origin)
    idx = np.frombuffer(data, "<u2", ni, origin + nv * 16)
    # Car metadata can cover adjacent rows. Work on the original contiguous
    # input ranges and preserve the compact car metadata as written.
    b = b.copy()
    b[:, 1] = np.diff(np.append(b[:, 0], ni))
    assert (b[:, 1] > 0).all()
    old = spans(b, idx)
    remap = np.zeros(nv, dtype="u2")
    allv = v.copy()
    banks = np.unique(b[:, 3])
    assert banks[0] == 0 and np.all(b[1:, 3] >= b[:-1, 3])
    for o, end in zip(map(int, banks), list(map(int, banks[1:])) + [nv]):
        group = b[b[:, 3] == o]
        n = end - o
        lo = int(group[0, 0])
        hi = int(group[-1, 0] + group[-1, 1])
        vv = idx[lo:hi]
        assert n <= 65535 and vv.max() < n
        # The first drift archive predates the texture-first sort.
        priority = np.arange(len(vv), dtype="i8")
        if not legacy:
            priority += np.repeat(group[:, 2].astype("i8"), group[:, 1].astype("i8")) * len(vv)
        first = np.full(n, np.iinfo("i8").max, dtype="i8")
        np.minimum.at(first, vv, priority)
        order = np.argsort(first, kind="stable")
        remap[o + order] = np.arange(n, dtype="u2")
        v[o:end] = allv[o + order]
        orig = allv[o:end][vv]
        vv[:] = remap[o:end][vv]
        assert np.array_equal(orig, v[o:end][vv])
    new = spans(b, idx)
    paving = bytearray((src / "paving.bin").read_bytes())
    _, m, t = struct.unpack_from("<3I", paving)
    pos = 12 + 4 * m
    for i in range(t):
        _, w, h, _ = struct.unpack_from("<4I", paving, pos)
        pos += 16 + 2 * w * h
    pos += 2 * 128 * 256 * 4
    count, amount = struct.unpack_from("<2I", paving, pos)
    assert pos + 8 + 32 * count + 2 * amount == len(paving)
    tiles = batches(paving, pos + 8, count)
    ground = np.frombuffer(paving, "<u2", amount, pos + 8 + 32 * count)
    spans(tiles, ground)
    offset = np.repeat(tiles[:, 3], tiles[:, 1].astype("i8"))
    before = allv[offset + ground]
    ground[:] = remap[offset + ground]
    assert np.array_equal(before, v[offset + ground])
    (dst / "square.bin").write_bytes(data)
    (dst / "paving.bin").write_bytes(paving)
    print(
        k,
        "indices",
        ni,
        amount,
        "median span",
        int(np.median(old)),
        int(np.median(new)),
        "sum",
        old.sum(),
        new.sum(),
        flush=True,
    )
