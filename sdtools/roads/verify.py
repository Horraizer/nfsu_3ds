"""Compare decoded road members with a second local archive, including legacy ABI.

Run with --pack NEW.bin --index NEW.routes.bin --reference OLD.bin and
--catalog routes30.inc (the old directory). Padding bytes in C++ records are
ignored for legacy comparison only. No game data is bundled with this test.
"""

import argparse
import re
import tempfile
from pathlib import Path

from archive import ROW, TAG, catalog, load_lz4, members
from padding import normalized


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ("pack", "index", "reference", "catalog"):
        parser.add_argument("--" + option, required=True, type=Path)
    args = parser.parse_args()
    names = catalog(args.catalog)
    rows = re.findall(r'",(\d+)u,(\d+)u,(\d+)u\},', args.catalog.read_text("ascii"))
    library = load_lz4()
    identical = 0
    with tempfile.TemporaryDirectory(dir=args.index.parent) as tmp:
        legacy = Path(tmp) / "legacy.bin"
        legacy.write_bytes(
            ROW.pack(TAG, args.reference.stat().st_size, len(names))
            + b"".join(ROW.pack(*map(int, row)) for row in rows)
        )
        new = members(args.pack, args.index, names, library)
        old = members(args.reference, legacy, names, library)
        for (a, current), (b, reference) in zip(new, old, strict=True):
            assert a == b and len(current) == len(reference) == names[a]
            if current != normalized(a, current):
                raise ValueError(f"Uninitialized padding in {a}")
            if current != normalized(a, reference):
                raise ValueError(f"Member content mismatch in {a}")
            identical += current == reference
    print(
        f"Verified {len(names)} members, {identical} byte-identical, "
        f"{len(names) - identical} differ only in C++ padding"
    )


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run with assertions enabled")
    main()
