import struct

import numpy as np


def load():
    with open("drive.raw", "rb") as f:
        return read(f)


def read(f):

    def getU():
        return struct.unpack("<I", f.read(4))[0]

    def arr(dtype):
        return np.fromfile(f, dtype=dtype, count=getU())

    path = arr("4f")
    snaps = arr("f,u4,u4")
    calls = arr("u4")
    batch = arr("u4,u4,u4,u4,f,f,f,f")
    verts = arr("3f,2f,4u1")
    tex = []
    for i in range(getU()):
        size = getU()
        w, h, fmt = struct.unpack("<III", f.read(12))
        b = f.read(size - 12)
        tex.append((w, h, fmt, b))
    assert not f.read()
    return path, snaps, calls, batch, verts, tex
