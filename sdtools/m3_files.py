"""Exact 3DS inputs and outputs for the optional Most Wanted M3 GTR."""
import hashlib


AUDIO = "Addons/M3GTR.audio.bin"
HUD = "hud-M3GTR.bin"
CAR = "shop/M3GTR/cars.bin"
M3_FILES = frozenset({AUDIO, HUD, CAR})
SOURCES = {AUDIO: "addons/M3GTR.audio.bin", HUD: "ui", CAR: "cars"}

# The instruments depend on Underground. The model also uses its matching
# license plate and 20 Supra wings. The donor supplies the body and engine.
_HUD = {
    None: (2133306, "d6238e4d479b4f0fa171290f3c0a423209701a900d4d6428f34d93196eefb33f"),
    "ps": (2133168, "3e32429d907694a182e5b4917c5b5e57c1774a5988839f772fe9e2934c43a53b"),
    "gc": (2133168, "fb66d018c5a03597d25747d4776f0af66f077fb44b34fd639f509996fab52369"),
    "xb": (2133168, "ed7ab53df4286f511632d9ea1f23bf59682d24fdad9cda39590a3b8dfd190dcb"),
}
_MODELS = {
    "ps": (2096108, "58a53e10ee779deb5835b6c359e9f0456a9f063079e67e2ff07cbed30c91755a"),
    "pc": (7910552, "e593c05422112341213a4ec95d11453270261516c53a1bdae38400b5a813b79c"),
}
_AUDIO = {
    "ps": (414553, "7ee6868adac986d20fca6b7e8541dc4ac7d79d29269ee4cadc9e88e915a36e4b"),
    "pc": (305881, "e5f297a36bb368ddac11fb2a3f3933459e595c64f09aec0dae5e6c659cde861c"),
}
# (Most Wanted donor, Underground edition) -> (garage input, 3DS model)
_PAIRS = {
    ("pc", None): (
        (7934630, "cbd172fcdc6f2443f953d16a53112fc60963aa4cdad141636c140b5ecd63e7a7"),
        (1874094, "f636e66eaf7396deba162e544445167174aaa7c901618925dcbd2ad1e27bd450"),
    ),
    ("pc", "ps"): (
        (7924910, "1c4f8f784d7e864f3e867986a4d7a8ba68309f5c0e745abd699874292c753f1a"),
        (1868954, "9aeb8fe09bb0700ac4ff039568bc88d333d4329e479d13522e7e81ae115111f4"),
    ),
    ("pc", "gc"): (
        (7923362, "1753e845e5842a1cf69b950b9f4cd2b4b2376ba02bd3c44c29a14d964392f9a7"),
        (1868794, "c737125a37d074ca3581cba22d86b6eef70fdc33172b217c3106080e19fe3aaf"),
    ),
    ("pc", "xb"): (
        (7934630, "cbd172fcdc6f2443f953d16a53112fc60963aa4cdad141636c140b5ecd63e7a7"),
        (1874094, "f636e66eaf7396deba162e544445167174aaa7c901618925dcbd2ad1e27bd450"),
    ),
    ("ps", None): (
        (4000196, "db007cb85fe02059d5d9b24422ac59675a95b87d115c194f13579302b36fda3a"),
        (1325302, "9839641d8e60e5876a852f2eac6c285961ecb8471b40382d4c5a3fa56cb945a8"),
    ),
    ("ps", "ps"): (
        (3990476, "98900b0939fce5e48c2ccf9faf612e3d31115a7ad6f7b5f5ff9374d96112ab06"),
        (1320162, "55ea183c87905140151fdf75c7409747a7c4716eebbf4563cd02487da595a61a"),
    ),
    ("ps", "gc"): (
        (3988928, "18d49edc426a07d4b635913c419f8faa650de75f55b5a6df8d09a4e11b1d199b"),
        (1320002, "5ad276e435d3e02c5f3645c54b2fad23dff4a9610066a527c7adb960dca0a9d1"),
    ),
    ("ps", "xb"): (
        (4000196, "db007cb85fe02059d5d9b24422ac59675a95b87d115c194f13579302b36fda3a"),
        (1325302, "9839641d8e60e5876a852f2eac6c285961ecb8471b40382d4c5a3fa56cb945a8"),
    ),
}


def expected(donor, edition=None):
    """Return the three required RomFS identities for a verified pair."""
    if (donor, edition) not in _PAIRS:
        raise ValueError("Unsupported Most Wanted and Underground combination")
    return {AUDIO: _AUDIO[donor], HUD: _HUD[edition], CAR: _PAIRS[donor, edition][1]}


def identify(root, edition=None):
    """Check the entire input set together, including the UG-specific garage."""
    actual = {}
    for name in ("M3GTR.bin", "M3GTR.garage.bin", "M3GTR.audio.bin"):
        path = root / name
        if path.is_file():
            with path.open("rb") as stream:
                actual[name] = path.stat().st_size, hashlib.file_digest(stream, "sha256").hexdigest()
    for donor, model in _MODELS.items():
        pair = _PAIRS.get((donor, edition))
        if pair and actual == {"M3GTR.bin": model, "M3GTR.garage.bin": pair[0],
                               "M3GTR.audio.bin": _AUDIO[donor]}:
            return donor
    raise ValueError(f"Missing or incompatible M3GTR.bin, M3GTR.garage.bin or M3GTR.audio.bin "
                     f"in {root} for Underground {edition or 'pc'}")


def manifest_donor(files, edition=None):
    """Recognize stock or one complete matching M3 set in a prepared manifest."""
    actual = {}
    for name, source in SOURCES.items():
        key = "romfs/" + name
        if key not in files:
            continue
        row = files[key]
        if (not isinstance(row, dict) or row.get("source") != source
                or row.get("status") != (edition or "reference")
                or type(row.get("size")) is not int):
            raise ValueError(f"Invalid M3 manifest entry {key}")
        actual[name] = row["size"], row.get("sha256")
    if not actual:
        return None
    for donor in _MODELS:
        if actual == expected(donor, edition):
            return donor
    raise ValueError("Incomplete or incompatible M3 manifest entries")
