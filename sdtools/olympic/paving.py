# Reuse immutable world geometry and the original asphalt sources.
import struct
import sys
from pathlib import Path

import numpy as np
from square import decode, load_drive, tile

path, _, _, batch, verts, tex, meta = load_drive()
road = [i for i, m in enumerate(meta) if m[3] == "track_linear_textured" and m[5] == "1"]
assert len(road) == 200 and len(meta) == len(batch)
# Include broad, drive-height floors which use ordinary opaque materials.
# The parking aprons, pavement and intersections are not all marked reflective.
from scipy.spatial import cKDTree

tree = cKDTree(path[:, :2])
for i, m in enumerate(meta):
    if m[2] != "opaque" or m[3] != "track_textured":
        continue
    start, n, t, _, *_ = batch[i]
    a = verts["f0"][start : start + n].reshape(-1, 3, 3)
    b, c, e = a.transpose(1, 0, 2)
    cross = np.cross(c - b, e - b)
    area = np.linalg.norm(cross, axis=1)
    if not np.any((cross[:, 2] > 0.90 * area) & (area > 2)):
        continue
    xyz = a.mean(1)
    dist, j = tree.query(xyz[:, :2])
    valid = (cross[:, 2] > 0.90 * area) & (dist < 85) & (abs(xyz[:, 2] - path[j, 2] + 0.47) < 2.4)
    if area[valid].sum() > max(38, 0.42 * area.sum()):
        road.append(i)
with open("square.bin", "rb") as f:
    magic, npath, ns, nb, nc, ncall, nv, ni = struct.unpack("<8I", f.read(32))
    assert nb == len(batch)
    f.seek(16 * npath + 12 * ns, 1)
    desc = np.fromfile(f, "u4,u4,u4,u4,4f", nb)
    f.seek(4 * (nc + ncall), 1)
    vtx = np.fromfile(f, "4i2,2i2,4u1", nv)
    ind = np.fromfile(f, "<u2", ni)


# Capture multi-level and unmarked surfaces from collision support rather
# than assuming one height per route station.
def support(desc, vtx, ind, meta):
    polys = np.fromfile("support.raw", dtype="<f4").reshape(-1, 4, 3)
    xy = polys.astype(float) - [1400, 240, 0]
    a, b, c, _ = xy.transpose(1, 0, 2)
    normal = np.cross(b - a, c - a)
    points = xy[np.abs(normal[:, 2]) > 0.9 * np.linalg.norm(normal, axis=1)].mean(1)
    # Extra eyes for long shortcuts and decks which are vertically separate.
    dist, nearest = tree_path.query(points[:, :2])
    offset = (dist > 16) | (np.abs(points[:, 2] + 0.48 - localPath[nearest, 2]) > 4)
    p = points[offset]
    cell = np.floor(p / [44.0, 44.0, 8.0])
    center = (cell + 0.5) * [44.0, 44.0, 8.0]
    order = np.argsort(np.linalg.norm(p - center, axis=1), kind="stable")
    _, index = np.unique(cell[order], axis=0, return_index=True)
    eyes = p[order[index]] + [0, 0, 0.48]
    packed = np.column_stack([eyes, np.zeros(len(eyes))]).astype("<f4")
    Path("shoulders.dat").write_bytes(struct.pack("<I", len(packed)) + packed.tobytes())
    triangles = []
    owners = []
    for i, m in enumerate(meta):
        if m[2] != "opaque" or "track" not in m:
            continue
        start, n, _, bank, _ = desc[i]
        p = (
            vtx["f0"][ind[start : start + n].astype(int) + int(bank), :3].reshape(-1, 3, 3).astype(float)
            / 32
        )
        a, b, c = p.transpose(1, 0, 2)
        normal = np.cross(b - a, c - a)
        keep = (normal[:, 2] > 0.8 * np.linalg.norm(normal, axis=1)) & (normal[:, 2] > 0.002)
        if not np.any(keep):
            continue
        triangles.append(p[keep])
        owners.extend([i] * int(keep.sum()))
    tris = np.concatenate(triangles)
    owners = np.array(owners)
    tree = cKDTree(tris.mean(1)[:, :2])
    for point, ids in zip(points, tree.query_ball_point(points[:, :2], 21)):
        a, b, c = tris[ids].transpose(1, 0, 2) - point
        cross = lambda u, v: u[:, 0] * v[:, 1] - v[:, 0] * u[:, 1]
        u, v, w = cross(b, c), cross(c, a), cross(a, b)
        z = (a[:, 2] * u + b[:, 2] * v + c[:, 2] * w) / (u + v + w)
        matches = (u >= -0.005) & (v >= -0.005) & (w >= -0.005) & (abs(z) < 0.29)
        assert matches.any(), point
        yield set(owners[ids][matches].tolist())


localPath = path[:, :3] - [1400, 240, 0]
tree_path = cKDTree(localPath[:, :2])
floors = list(support(desc, vtx, ind, meta))
covered = set(road)
for candidates in floors:
    if not (candidates & covered):
        covered.update(candidates)
road = sorted(covered)
print("checked support", len(floors))

# Keep the lane stripe legible. Most lane textures are long strips.
hi = {}
console = __name__ == "__main__" and len(sys.argv) == 2
if console:
    import materials

    slots = materials.indices(sys.argv[1])
    strips = {slots[key] for key in materials.STRIPS}
    aprons = {slots[key] for key in materials.APRONS}
for i in sorted({int(meta[j][1]) for j in road}):
    w, h, fmt, b = tex[i]
    strip = i in strips if console else h == 1024
    apron = i in aprons if console else i in (92, 93, 94, 307, 352)
    if not strip and not apron:
        continue
    a = decode(*tex[i])
    # Preserve the original asphalt variation in the alpha channel as a small
    # luminance variation. Do not introduce transparent fragments on the road.
    c = a.copy()
    lum = a[:, :, 3].astype(float)
    c[:, :, :3] = np.clip(
        (a[:, :, :3].astype(float) - 76) * 1.13 + 76 + ((lum - lum.mean()) * 0.054)[:, :, None], 0, 255
    )
    hi[i] = tile(c, 512 if strip else 256, False)
if console and set(hi) != strips | aprons:
    raise ValueError("Missing Olympic road or lane marking")
# Project a single RGBA cookie onto the actual packed triangles.
# Data is stored top to bottom. Coordinates are in the car's right/forward axes.
y, x = np.mgrid[-4:14:256j, -3.75:3.75:128j]


def sat(t):
    return np.clip(t, 0, 1)


def smooth(t):
    t = sat(t)
    return t * t * (3 - 2 * t)


edge = smooth((3.72 - abs(x)) / 0.42) * smooth((y + 3.96) / 0.55) * smooth((13.9 - y) / 2.4)
f = np.maximum(0, y - 1.8)
cone = np.zeros_like(x)
tail = np.zeros_like(x)
for side in [-1, 1]:
    center = side * (0.55 + f * 0.081)
    beam = np.exp(-(((x - center) / (0.44 + f * 0.20)) ** 2))
    cone += beam * (0.70 * np.exp(-(((f - 3.5) / 4.7) ** 2)) + 0.26 * np.exp(-(((f - 6.3) / 6.0) ** 2)))
    tail += np.exp(-(((x - side * 0.56) / 0.39) ** 2) - ((y + 2.32) / 0.64) ** 2)
cone = smooth((y - 1.72) / 1.7) * sat(cone)
shade = sat(
    0.82 * np.exp(-((x / 0.99) ** 6) - (y / 2.22) ** 6)
    + 0.48 * np.exp(-((x / 1.21) ** 4) - (y / 2.42) ** 4)
)


# Use straight alpha. The dark footprint softens at the wheels.
def stamp(braking):
    air = shade * 0.91
    light = cone * 0.285
    red = tail * (0.265 if braking else 0.102)
    opacity = air + light + red
    rgba = np.zeros((256, 128, 4), "u1")
    rgba[:, :, :3] = np.clip(
        (
            air[:, :, None] * [2, 2, 6]
            + light[:, :, None] * [204, 212, 221]
            + red[:, :, None] * [240, 28, 6]
        )
        / np.maximum(0.0001, opacity[:, :, None]),
        0,
        255,
    )
    rgba[:, :, 3] = np.rint(255 * sat(opacity) * edge)
    assert not np.any(rgba[[0, -1], :, 3]) and not np.any(rgba[:, [0, -1], 3])

    def morton(z):
        return (z & 1) | ((z & 2) << 1) | ((z & 4) << 2)

    row, col = np.indices(rgba.shape[:2])
    index = (row // 8 * 16 + col // 8) * 64 + morton(col) + 2 * morton(row)
    out = np.zeros((128 * 256, 4), "u1")
    out[index] = rgba[:, :, ::-1]
    return out.tobytes()


with open("romfs/paving.bin", "wb") as out:
    out.write(struct.pack("<III", 0x31564150, len(road), len(hi)))
    out.write(np.asarray(road, "<u4").tobytes())
    for i, a in hi.items():
        out.write(struct.pack("<I", i))
        out.write(a)
    out.write(stamp(False))
    out.write(stamp(True))
print("paving", len(road), "textures", len(hi), "bytes", sum(map(len, hi.values())))
# Group spatial neighbours within each original bank/material. The entire
# asphalt set is available from off-route cameras, independent of the PVS.
from collections import defaultdict

bins = defaultdict(list)
for j in road:
    first, n, t, bank, bounds = desc[j]
    assert t == int(meta[j][1]) and n % 3 == 0
    ids = ind[first : first + n].reshape(-1, 3)
    xyz = vtx["f0"][int(bank) + ids.astype("i4"), :3].astype(float) / 32
    for vertices, (a, b) in zip(ids, np.floor(xyz.mean(1)[:, :2] / 24).astype(int)):
        bins[int(bank), int(t), a, b].append(vertices)
mesh = []
pieces = []
count = 0
for key, items in sorted(bins.items()):
    bank, t, *_ = key
    ids = np.array(items, "<u2").ravel()
    pts = vtx["f0"][bank + ids.astype(int), :3].astype(float) / 32
    origin = (pts.min(0) + pts.max(0)) * 0.5
    radius = np.linalg.norm(pts - origin, axis=1).max() + 0.06
    assert radius < 73, (radius, key)
    pieces.append(struct.pack("<4I4f", count, len(ids), t, bank, *origin, radius))
    mesh.append(ids.tobytes())
    count += len(ids)
assert count == sum(int(desc[i][1]) for i in road)
with open("romfs/paving.bin", "ab") as out:
    out.write(struct.pack("<II", len(pieces), count))
    out.write(b"".join(pieces + mesh))
print("tiles", len(pieces), "triangles", count // 3)

lights = []
car_lights = []
for row in Path("night.txt").read_text("ascii").splitlines():
    if row.startswith("C "):
        car_lights.append(list(map(float, row.split()[1:])))
    if not row.startswith("L "):
        continue
    x, y, z, h = map(float, row.split()[1:])
    if h < z - 0.05:
        lights.append([x - 1400, y - 240, z, h])
Path("romfs/roadlights.bin").write_bytes(
    struct.pack("<I", len(lights)) + np.asarray(lights, "<f4").tobytes()
)
print("lamp reflections", len(lights))
if not car_lights or not lights:
    raise ValueError("missing Olympic lighting")
Path("romfs/lights.bin").write_bytes(np.asarray(car_lights, "<f4").tobytes())
