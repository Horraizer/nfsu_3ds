"""Fixed-width data layout shared by the host and the handheld reader."""

import struct


def normalized(name, raw):
    """Clear only the alignment gaps in the little-endian handheld ABI."""
    leaf = name.rsplit("/", 1)[-1]
    if leaf not in {"field.bin", "field0.bin", "field2.bin", "contact.bin", "world.bin"}:
        return raw
    data = bytearray(raw)

    def word(off):
        return struct.unpack_from("<I", data, off)[0]

    def clear(off, count):
        data[off : off + count] = bytes(count)

    def spec(off):
        # Approximation mode, aero, nitrous, drift and CarDamageLayout.
        for gap in (513, 521, 533, 549):
            clear(off + gap, 3)
        clear(off + 643, 1)
        return off + 824

    def array(off, size):
        return off + 4 + size * word(off)

    def hull(off):
        off = array(off, 12)
        count = word(off)
        off += 4
        for _ in range(count):
            off = array(off, 4)
        return off

    if leaf == "world.bin":
        # Placed objects precede props. Only RaceProp::spec contains the
        # native VehicleSpec alignment holes in this stream.
        off = 4
        for _ in range(word(0)):
            off = hull(off + 16 + 64) + 2
        props = word(off)
        off += 4
        for _ in range(props):
            off = spec(off + 16)
            off = hull(off + 16 + 24 + 24)
            off += 36 + 1 + 24 + 4 + 4 + 12 + 4 + 1 + 168 + 24 + 32
        assert off + 4 * props == len(data)
    elif leaf == "contact.bin":
        assert data[:4] == b"PHQ3" and word(4) == 824
        polys, cells, indices, nodes, faces = struct.unpack_from("<5I", data, 56)
        off = spec(76) + 40 + polys * 52 + cells * 16 + nodes * 24
        off += indices * 4 + faces * 80
        for size, used in ((48, 44), (32, 28), (32, 30)):
            for i in range(word(off)):
                clear(off + 4 + i * size + used, size - used)
            off = array(off, size)
        assert off < len(data)
    else:
        assert data[:4] in (b"DED1", b"DED2") and word(4) == 168
        timed = data[:4] == b"DED2"
        rivals = word(12) if timed else 3
        traffic = word(8)
        off = hull(28 if timed else 12) + 168 + 12 + 44
        for _ in range(rivals):
            off = spec(off)
            clear(off + 41, 7)
            off = hull(off + 48)
            off = array(array(off, 1), 1) + 10
        for _ in range(traffic):
            off = array(hull(spec(off)), 1) + 4
        assert off == len(data)
    assert len(data) == len(raw)
    return bytes(data)
