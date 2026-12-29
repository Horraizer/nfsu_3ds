"""Convert transient RGBA layers and room geometry to 3DS GPU data."""

from collections import defaultdict
import ctypes as ct
import struct

import numpy as np


def tile(image, cap, blend):
    """Downsample then write 8x8 Morton tiles in RGBA4 or RGB5_A1."""
    h, w = image.shape[:2]
    while max(h, w) > cap:
        a = 2 if h > 8 else 1
        b = 2 if w > 8 else 1
        image = image.reshape(h//a, a, w//b, b, 4).mean((1, 3)).astype("u1")
        h, w = image.shape[:2]
    if min(w, h) < 8:
        image = np.repeat(image, max(1, 8//w), axis=1)
        image = np.repeat(image, max(1, 8//h), axis=0)
        h, w = image.shape[:2]
    if w < 8 or h < 8 or w & (w-1) or h & (h-1):
        raise ValueError(f"Unsupported texture {w}x{h}")
    r, g, b, a = image.astype("u2").transpose(2, 0, 1)
    if blend:
        color = ((r >> 4) << 12) | ((g >> 4) << 8) | ((b >> 4) << 4) | (a >> 4)
    else:
        color = ((r >> 3) << 11) | ((g >> 3) << 6) | ((b >> 3) << 1) | (a >= 78)

    def morton(v):
        return (v & 1) | ((v & 2) << 1) | ((v & 4) << 2)

    y, x = np.indices((h, w))
    index = ((y//8)*(w//8) + x//8)*64 + 2*morton(y) + morton(x)
    pixels = np.empty(h*w, dtype="<u2")
    pixels[index] = color
    return struct.pack("<III", w, h, int(blend)) + pixels.tobytes()


def icons(temp):
    entries = {}
    with (temp/"symbols.raw").open("rb") as stream:
        while key := stream.read(4):
            code, = struct.unpack("<I", key)
            pixels = np.fromfile(stream, "u1", 128*64*4).reshape(32, 2, 64, 2, 4).astype("f")
            alpha = pixels[..., 3:]
            # Alpha-weighted filter avoids dark borders on the small icons.
            rgb = (pixels[..., :3]*alpha).sum((1, 3)) / np.maximum(1, alpha.sum((1, 3)))
            entries[code] = np.concatenate([rgb, alpha.mean((1, 3))], axis=2).round()
    if not 1 <= len(entries) <= 128:
        raise ValueError("Invalid icon count")
    atlas = np.zeros((512, 512, 4), "u1")
    for i, key in enumerate(sorted(entries)):
        x, y = i%8*64, i//8*32
        atlas[y:y+32, x:x+64] = entries[key]
    header = struct.pack("<I", len(entries)) + np.array(sorted(entries), "<u4").tobytes()
    (temp/"romfs/icons.bin").write_bytes(header + tile(atlas, 512, True)[12:])


def covers(temp, lz4, edition=None):
    # book33.inc is compiled into the game. Lexical filename order and the
    # exact compressed lengths are part of its lookup table.
    layers = sorted((temp/"covers").glob("*.raw"))
    if len(layers) != 72:
        raise ValueError(f"Expected 72 cover layers, got {len(layers)}")
    directory = bytearray()
    compressed = ct.create_string_buffer(131072+4096)
    with (temp/"romfs/book33.bin").open("wb") as out:
        for path in layers:
            white, black = np.fromfile(path, "u1").reshape(2, 240, 320, 4)[..., :3].astype("i4")
            alpha = (255 - np.median(white-black, 2).astype("i4")).clip(0, 255)
            opacity = alpha[:, :, None]
            color = ((black*255 + opacity//2) // np.maximum(1, opacity)).clip(0, 255)
            crop = np.zeros((256, 256, 4), "u1")
            crop[:240, :192] = np.dstack((color, alpha))[:, 64:256]
            raw = tile(crop, 256, True)[12:]
            size = lz4.LZ4_compress_HC(raw, compressed, len(raw), len(compressed), 8)
            if size <= 0:
                raise ValueError(f"LZ4 failed for {path.name}")
            if edition:
                directory.extend(struct.pack("<II", out.tell(), size))
            out.write(compressed.raw[:size])
        if edition:
            out.write(directory)
            out.write(struct.pack("<I4s", len(layers), b"BK54"))


def room(temp):
    images = {}
    draws = defaultdict(list)
    with (temp/"tunnel.raw").open("rb") as stream:
        while record := stream.read(28):
            w, h, test, blend, size, count, mesh = struct.unpack("<7I", record)
            if size != w*h*4 or not count or count%3:
                raise ValueError("Invalid room draw")
            image = np.fromfile(stream, "u1", size).reshape(h, w, 4)
            vertices = np.fromfile(stream, "3f,2f,4u1", count=count)
            if len(vertices) != count:
                raise ValueError("Truncated room geometry")
            # Floor alpha encodes reflectance. Keep the asphalt opaque.
            if mesh == 0:
                test = 0
            if not test and not blend:
                image[:, :, 3] = 255
            cap = 256 if mesh == 0 or max(w, h) > 256 else 128
            texture = tile(image, cap, bool(blend))
            index = images.setdefault(texture, len(images))
            packed = np.zeros(count, dtype="4i2,2f,4u1")
            xyz = vertices["f0"][:, [0, 2, 1]] * [1, -1, 1]
            if not np.isfinite(xyz).all() or abs(xyz).max() >= 1024:
                raise ValueError("Room coordinate out of range")
            packed["f0"][:, :3] = np.rint(xyz*32)
            packed["f0"][:, 3] = 1
            uv = vertices["f1"].reshape(-1, 3, 2)
            uv -= np.floor(uv.mean(axis=1, keepdims=True))
            if not np.isfinite(uv).all():
                raise ValueError("Invalid room texture coordinates")
            packed["f1"] = uv.reshape(-1, 2)*1024
            packed["f2"] = vertices["f2"]
            if not blend:
                packed["f2"][:, 3] = 255
            if mesh == 0:
                packed["f2"][:, :3] = np.clip(vertices["f2"][:, :3].astype("f")*1.6, 0, 255)
            mode = 3 if blend == 2 else 2 if blend else int(bool(test))
            draws[mode, index].append(packed)

    table = bytearray()
    data = bytearray()
    base = 0
    for mode, index in sorted(draws):
        batch = np.concatenate(draws[mode, index])
        xyz = batch["f0"][:, :3].astype("f") / 32
        low, high = xyz.min(0), xyz.max(0)
        table.extend(struct.pack("<4I6f", mode, index, base, len(batch),
                                 *((high+low)*.5), *((high-low)*.5)))
        data.extend(batch.tobytes())
        base += len(batch)
    header = struct.pack("<4I", 0x37524d55, len(images), len(draws), base)
    (temp/"romfs/room.bin").write_bytes(header + b"".join(images) + table + data)
