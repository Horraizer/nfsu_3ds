import struct
import sys
from pathlib import Path

import numpy as np
from survey import load
from textures import decode, tile

roadMeta = list(map(int, sys.argv[1:4]))
legacy = "legacy" in sys.argv
path, snaps, calls, batch, verts, tex = load()
car = batch["f3"] > 0
cartex = set(batch["f2"][car])
# Respect opaque materials even if their alpha channel encodes wetness.
# Alpha-tested cutouts with transparent pixels still use the alpha test.
meta = [s.split() for s in Path("materials.txt").read_text("ascii").splitlines()]
assert len(meta) == len(batch)
modes = {
    "opaque": 0,
    "alpha_tested": 1,
    "source_over": 2,
    "additive": 3,
    "alpha_tested_additive": 3,
}
blendtex = {int(row[1]) for row in meta if modes[row[2]] >= 2}
tail = {int(row[1]) for row in meta if row[4] == "2"}
road = {int(row[1]) for row in meta if row[5] == "1"}
shadow = {int(row[1]) for row in meta if row[3] == "car_shadow_textured"}
texblob = []
for i, rec in enumerate(tex):
    img = decode(*rec).copy()
    texblob.append(tile(img, 128 if i in cartex or i in road else 64, i in blendtex))
# Reserve 10 bits for the texture. Player materials live in the grid pack.
keep = range(len(tex)) if legacy else sorted(set(map(int, batch["f2"][~car])))
mapping = {}
images = []
seen = {}
for i in keep:
    blob = texblob[i]
    key = (i if legacy or i in road else None, blob)
    if key not in seen:
        seen[key] = len(images)
        images.append(blob)
    mapping[i] = seen[key]
texblob = images
batch["f2"] = [mapping.get(int(i), 0) for i in batch["f2"]]
Path("map.txt").write_bytes(
    (" ".join(str(mapping.get(i, -1)) for i in range(len(tex)))).encode("ascii")
)
stride = 1024 if len(texblob) <= 1024 else 2048
print("texture count", len(texblob), "tex MiB", sum(map(len, texblob)) / 1048576)
origin = np.array([*roadMeta[-3:-1], 0], dtype="f")
scale = roadMeta[-1]
Path("origin.txt").write_text(f"{roadMeta[0]} {roadMeta[1]} {scale}", encoding="ascii")
path[:, :3] -= origin
for i in range(3):
    batch["f" + str(i + 4)][~car] -= origin[i]
isc = np.repeat(car, batch["f1"].astype(int))
xyz = verts["f0"].copy()
xyz[~isc] -= origin
print("ranges", xyz.min(0), xyz.max(0), flush=True)
# Saturating rare corrupt UV records prevents wrap in the packed input.
uv = verts["f1"].reshape(-1, 3, 2)
limit = 31.95
shift = np.rint(
    (np.maximum.reduceat(verts["f1"], batch["f0"]) + np.minimum.reduceat(verts["f1"], batch["f0"]))
    * 0.5
)
shift = np.repeat(shift, (batch["f1"] // 3).astype(int), axis=0)
m = np.max(np.abs(uv - shift[:, None, :]), axis=1) > limit
shift[m] = np.floor(uv.mean(1))[m]
uv -= np.floor(uv.mean(1, keepdims=True)) if legacy else shift[:, None, :]
uv = np.nan_to_num(uv).reshape(-1, 2)
packed = np.zeros(len(verts), dtype="4i2,2i2,4u1")
packed["f0"][:, :3] = np.rint(xyz * scale).clip(-32767, 32767)
packed["f0"][:, 3] = 1
packed["f1"] = np.rint(uv * 1024).clip(-32767, 32767)
packed["f2"] = verts["f2"]
assert packed.itemsize == 16
# Local vertex indices for each static bank.
banks = []
idxs = []
base = 0
index = 0
total = 0
desc = np.zeros(len(batch), dtype="u4,u4,u4,u4,4f")
for i in range(len(batch)):
    b = batch[i]
    if b["f0"] + b["f1"] - base > 115000 or i == len(batch) - 1:
        end = i if i < len(batch) - 1 else i + 1
        top = int(batch[end - 1]["f0"] + batch[end - 1]["f1"])
        while True:
            vv, iv = np.unique(packed[base:top].view("V16"), return_inverse=True)
            if len(vv) < 65535:
                break
            top = int(batch[end - 1]["f0"])
            end -= 1
        assert end > index
        for j in range(index, end):
            x = batch[j]
            desc[j] = (
                x["f0"],
                x["f1"],
                x["f2"] + stride * modes[meta[j][2]],
                total,
                [x["f4"], x["f5"], x["f6"], x["f7"]],
            )
        total += len(vv)
        banks.append(vv.tobytes())
        idxs.append(iv.astype("<u2").tobytes())
        base = top
        index = end
assert index == len(batch)
assert sum(len(b) for b in idxs) == len(verts) * 2
print("vertices", total, "bank count", len(banks))
sequence = []


def order(ix):
    return sorted(
        set(map(int, ix)),
        key=lambda j: (int(desc["f2"][j]) // stride, int(desc["f3"][j]), int(desc["f2"][j]), j),
    )


cars = order(np.where(car)[0])
cars.sort(key=lambda j: 0 if int(batch[j][2]) in shadow else 1)
# Merge adjacent car ranges, preserving pass, texture and local index bank.
compact = []
for i in cars:
    if compact:
        last = desc[compact[-1]]
        if last[0] + last[1] == desc[i][0] and last[2] == desc[i][2] and last[3] == desc[i][3]:
            last[1] += desc[i][1]
            continue
    compact.append(i)
print("car batches", len(cars), len(compact))
cars = compact
cars = [0]
snaps = snaps[::4].copy()
# Keep the complete 360 degree visibility of nearby cells. Road is always submitted separately.
radius = desc["f4"][:, 3]
ordered = np.asarray(order(np.flatnonzero(~car)), dtype=int)
lens = []
for i, sn in enumerate(snaps):
    mid = path[np.argmin(abs(path[:, 3] - sn["f0"])), :2]
    ids = ordered[
        np.linalg.norm(desc["f4"][ordered, :2] - mid, axis=1) < 510 + radius[ordered] * 1.8
    ]
    seq = ids.tolist()
    sn["f1"] = len(sequence)
    sn["f2"] = len(seq)
    sequence.extend(seq)
    lens.append(len(seq))
out = Path("romfs")
out.mkdir(exist_ok=True)
with (out / "square.bin").open("wb") as f:
    f.write(
        struct.pack(
            "<8I",
            0x324C5351,
            len(path),
            len(snaps),
            len(desc),
            len(cars),
            len(sequence),
            total,
            len(verts),
        )
    )
    for v in [path, snaps, desc, np.array(cars, dtype="<u4"), np.array(sequence, dtype="<u4")]:
        f.write(v.tobytes())
    for part in banks + idxs:
        f.write(part)
    f.write(struct.pack("<I", len(texblob)))
    for t in texblob:
        f.write(t)
    print("MiB", f.tell() / 1048576, "calls", min(lens), max(lens))
