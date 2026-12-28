"""Build both reduced meshes for every rival and traffic car."""

import collections
import os
import struct
from pathlib import Path

import numpy as np
from tiles import unpack

racers = int(os.getenv("GRID_RACERS", "4"))
# Generate render-only LODs. All original material groups, UVs and paint
# parameters survive. Weld positions globally, never UV or color seams.
V = np.dtype("4i2,4i2,4u1")


def simplify(blocks, cell, keep_roof=False):
    keys = [i for i, (t, b, g) in enumerate(blocks) if b % 16 == 0 and b // 16 not in (3, 4, 6, 9)]
    raw = np.concatenate([blocks[i][2] for i in keys])
    pts = raw["f0"][:, :3].astype(float)
    xyz, back = np.unique(pts, axis=0, return_inverse=True)
    back = back.reshape(-1)
    grid = np.rint(xyz / (cell * 2048)).astype("i4")
    _, ids = np.unique(grid, axis=0, return_inverse=True)
    ids = ids.reshape(-1)
    mid = np.stack([np.bincount(ids, weights=c) for c in xyz.T], axis=1) / np.bincount(ids)[:, None]
    # Prefer a real model point as the representative.
    dist = np.linalg.norm(xyz - mid[ids], axis=1)
    order = np.argsort(dist, kind="stable")
    _, pick = np.unique(ids[order], return_index=True)
    out = xyz[order[pick[ids]]]
    # Limit movement relative to the final point. Only revisit clusters
    # for which the existing mesh point violates the displacement bound.
    radius = cell * 2048 * 0.7
    far = np.linalg.norm(xyz - out, axis=1) > radius
    for group in np.unique(ids[far]):
        select = ids == group
        groupPoints = xyz[select]
        centers = np.vstack(
            (
                groupPoints,
                np.rint(groupPoints.mean(0)),
                np.rint((groupPoints.min(0) + groupPoints.max(0)) * 0.5),
            )
        )
        residual = np.linalg.norm(centers[:, None, :] - groupPoints[None, :, :], axis=2)
        best = np.lexsort((residual.sum(1), (residual > radius).sum(1)))[0]
        out[select] = np.where((residual[best] > radius)[:, None], groupPoints, centers[best])
    assert np.all(np.linalg.norm(xyz - out, axis=1) <= radius)
    # Preserve small disconnected roof accessories. Trace full components,
    # including UV seams, so the roof of a van is still free to simplify.
    if keep_roof:
        parent = np.arange(len(xyz))

        def root(i):
            while parent[i] != i:
                i = parent[i]
            return i

        for a, b, c in back.reshape(-1, 3):
            parent[root(b)] = root(a)
            parent[root(c)] = root(a)
        group = np.array([root(i) for i in range(len(parent))])
        highest = xyz[:, 2].max()
        for key in np.unique(group[xyz[:, 2] == highest]):
            member = group == key
            if member.sum() <= 16 and xyz[member, 2].min() >= highest - 0.2 * 2048:
                out[member] = xyz[member]
    pts = out[back]
    at = 0
    result = []
    for i, (tex, b, a) in enumerate(blocks):
        if i in keys:
            p = pts[at : at + len(a)]
            at += len(a)
            a = a.copy()
            a["f0"][:, :3] = p
            tr = p.reshape(-1, 3, 3)
            keep = np.any(np.cross(tr[:, 1] - tr[:, 0], tr[:, 2] - tr[:, 0]) != 0, axis=1)
            a = a.reshape(-1, 3)[keep].reshape(-1)
        if len(a):
            result.append((tex, b, a))
    return result


def pack(sets):
    chunks = []
    meta = []
    for level in sets:
        draw = []
        count = 0
        for tex, b, a in level:
            draw.append((count, len(a), tex, b))
            count += len(a)
            chunks.append(a)
        meta.append((count, len(draw), np.asarray(draw, "<u4").tobytes()))
    raw = np.concatenate(chunks)
    vv, ii = np.unique(raw.view("V20"), return_inverse=True)
    assert len(vv) < 65535
    print("levels", *[n // 3 for n, _, _ in meta], "vertices", len(vv))
    return (
        struct.pack("<II", len(vv), len(ii))
        + vv.tobytes()
        + ii.astype("<u2").tobytes()
        + b"".join(struct.pack("<II", n, b) + raw for n, b, raw in meta)
    )


def traffic(blocks, far, white):
    # Weld the entire closed body including glazing with the same map.
    # Discard only subpixel wheel detail. Tire shells are opaque.
    merged = []
    lamps = []
    shade = []
    for t, b, g in blocks:
        mode = b // 16
        if mode == 9:
            shade.append((t, b, g))
            continue
        if mode in (3, 4):
            g = g.copy()
            for q in g["f0"].reshape(-1, 6, 4):
                center = q[:, :3].mean(axis=0)
                q[:, [0, 2]] = np.rint(
                    center[[0, 2]]
                    + (q[:, [0, 2]] - center[[0, 2]]) * ([2.15, 3.25] if far else [1.51, 1.98])
                )
            lamps.append((t, b, g))
            continue
        if mode == 0 and t >= 1024:
            continue
        if mode == 1 and not far:
            # Texture detail is useful on a broadside vehicle well after small
            # brake discs have become smaller than a single pixel.
            merged.append((t, 0, g))
            continue
        g = g.copy()
        color = g["f2"]
        if mode == 1:
            w, h, img = images[t]
            points = g["f1"][:, :2].astype("f").reshape(-1, 3, 2)
            uv = np.floor(points.mean(1) * [w / 1024, h / 1024]).astype(int)
            sampled = img[uv[:, 1] % h, uv[:, 0] % w, :3].astype("f")
            # One dominant paint tone per face. Preserve dark wheel wells.
            tone = collections.Counter(map(tuple, img[:, :, :3].reshape(-1, 3))).most_common(1)[0][0]
            c = sampled * 0.34 + np.array(tone) * 0.66
            c[(sampled.max(1) < 40) & (g["f0"][:, 2].reshape(-1, 3).mean(1) < 740)] = 22
            color[:, :3] = np.clip(color[:, :3] * np.repeat(c, 3, axis=0) / 235, 0, 255)
        elif mode == 7:
            color[:, :3] = [16, 26, 39]
        else:
            color[:, :3] = [25, 26, 30]
        color[:, 3] = 255
        g["f1"] = 0
        merged.append((white, 0, g))
    groups = {}
    for t, b, g in simplify(merged, 0.465 if far else 0.232, True):
        groups.setdefault(t, []).append(g)
    if far:
        # The far body is one untextured, opaque, double-sided draw. Identical
        # triangles created by welding are resolved last-wins by GEQUAL.
        body = np.concatenate(groups[white])
        _, ix = np.unique(body["f0"][:, :3], axis=0, return_inverse=True)
        faces = np.sort(ix.reshape(-1, 3), axis=1)
        _, rev = np.unique(faces[::-1], axis=0, return_index=True)
        groups[white] = [body.reshape(-1, 3)[np.sort(len(faces) - 1 - rev)].reshape(-1)]
    return shade + [(t, 0, np.concatenate(chunks)) for t, chunks in groups.items()] + lamps


out = []
with open("romfs/cars.bin", "rb") as f:

    def ints(n):
        return struct.unpack(f"<{n}I", f.read(4 * n))

    magic, n = ints(2)
    assert magic == 0x3144464E
    images = []
    for j in range(n):
        w, h, fmt = ints(3)
        images.append((w, h, unpack(np.fromfile(f, "<u2", w * h), w, h, fmt)))
    assert images[-1][0] == 8 and np.all(images[-1][2] == 255)
    for actor in range(len(list(Path(".").glob("model*.raw")))):
        nv, ni, nd = ints(3)
        f.seek(48, 1)
        batches = [ints(4) for _ in range(nd)]
        verts = np.fromfile(f, V, nv)
        idx = np.fromfile(f, "u2", ni)
        if actor == 0:
            continue
        blocks = [
            (tex, b, verts[idx[start : start + n]])
            for start, n, tex, b in batches
            if not b % 16 or b // 16 == 8
        ]
        if actor >= racers:
            out.append(pack([traffic(blocks, k, len(images) - 1) for k in (False, True)]))
        else:
            out.append(pack([simplify(blocks, k) for k in (0.069, 0.195)]))
    assert not f.read()
Path("romfs/reduced.bin").write_bytes(struct.pack("<II", 0x33444F4C, len(out)) + b"".join(out))
