# New 3DS data preparation

Use a local English PC Underground 1.4 USA installation or the normalized
console inputs described below. The converter reads the source directories
without modifying them. Keep generated game data private. The scripts do
not retrieve assets.

Omit `--addons` to build Underground with all its original cars. The game
hides the optional BMW M3 GTR in Quick Race and New Game Plus when its
files are absent. To include it, add `--addons C:/games/Addons` pointing
to the directory containing `M3GTR.bin`, `M3GTR.audio.bin` and
`M3GTR.garage.bin` from your Most Wanted conversion. All three inputs
must match the expected identities when you specify this option.

## Convert from PC

Use the full release source tree. The five converter directories under
`sdtools` must be present. On Windows, use Python 3.12 with NumPy and SciPy,
the same GNU C++20 compiler used for the host libraries, an LZ4 DLL
(`lz4-1.dll`) and FFmpeg on PATH. Set `PORT_ROOT` to the absolute path of
the shared desktop port tree. Its matching `include`, `src`,
`build-release/generated` and `build-release/libnfsu_*.a` are required.
Use ASCII paths for all native tools and arguments, and two fresh,
non-overlapping directories for output and scratch files.

```powershell
$env:PORT_ROOT = 'C:/port'
py -3.12 -B sdtools/prepare.py --pc C:/games/UG --output C:/stage/output --work C:/stage/work
```

First the script copies the PC files listed in `catalog.tsv`. The host
exporters produce the opening course, physics, sound effects, speech and
the playlist index. The music exporter indexes the supplied local stream
and checks each decoded block against the handheld player's buffer size.
The field, cars, UI, Olympic and roads stages run in order. The roads
converter needs intermediates from earlier stages. Leave the workspace
intact until the command exits.

## Convert a normalized console edition

Use the same host toolchain as above with the matching edition-aware
libraries. Pass one edition to all three commands. Use `ps` for PS2, `gc`
for GameCube or `xb` for Xbox. For example, with an already normalized
GameCube tree prepared by the builder and a configured Windows devkitPro
installation, run the following from the 3DS project.

```powershell
py -3.12 -B sdtools/prepare.py --edition gc --pc C:/normalized/gc --work C:/gc/work --output C:/gc/sd
py -3.12 -B build_source.py --edition gc --pack-romfs C:/gc/work/romfs --output C:/gc/sd
py -3.12 -B build_source.py --edition gc --pc C:/normalized/gc --output C:/gc/sd/3ds/UGCareer50 --jobs 2
```

For console builds, `--pc` names the normalized source directory from
that edition, including its movie files, audio streams and converted
`FrontEnd/Tunnel.bin`. No separate PC installation is used. The source
names and identities are in `normalized.tsv` in PS2, GameCube, Xbox order.
Keep `manifest.json` beside `romfs/` until the archive has been written.
The roads stage builds the moving scenery table in `props54.bin` from
the same edition's final meshes. Preparation and packing both verify
that table against the selected edition.
The compiler generates edition-specific car and bank layouts. Do not
mix executables and data from different editions. The options
`--prepared` and `--reuse-grids` remain PC-only.

To add the BMW, pass `--addons C:/games/Addons` to the first command.
Use the three files generated together for your Most Wanted PC or PS2
Black Edition donor and chosen Underground edition. The garage uses that edition's Supra wings,
and the 3DS model uses its license plate. The converter checks all three
add-on files as a set and records the donor in `manifest.json`.

## Reuse a completed grid conversion

When repeating a PC conversion, point `--reuse-grids` at the previous
`work/worlds` directory containing the numbered grid subdirectories.
Choose a fresh output and workspace outside that directory.

```powershell
py -3.12 -B sdtools/prepare.py --pc C:/games/UG --addons C:/games/Addons --output C:/repeat/output --work C:/repeat/work --reuse-grids C:/stage/work/worlds
```

Only the roads stage receives this option. It verifies the existing grid
files, reruns the course survey and creates a new archive and matching
index. All earlier stages still run. This option cannot be combined with
`--prepared`, which skips all converters.

## Import prepared data

To reuse an earlier conversion without building desktop converters, add
`--prepared C:/stage` and use new destinations. The source directory should
contain `output/3ds` and `work/romfs`, or `3ds` and `romfs` side by side.
Include the original `work/manifest.json` (or `manifest.json` for side-by-side
data) and the matching `routes30.bin` for regenerated packs. A packed SD
image alone does not contain the required unpacked RomFS tree.

The legacy development layout is also accepted. Point `--prepared` to
the directory containing these inputs.

| Source relative to the prepared directory | Content |
| --- | --- |
| `fix33/emutest/user/sdmc/3ds/SquareData/v2` | Square and matching music stream/index |
| `fix41/fs33` | Base RomFS |
| `fix49d/extras46` | Additional styles and marks |
| `fix44/cue32.bin`, `fix44/uv33.bin` | Additional runtime data |
| `sprint29/ready31/3ds/UGCareer31/roads30.bin` | Packed roads |
| `sprint29/wide/routes30.inc` | Canonical directory when `port/routes30.inc` is absent |

Both layouts read direct copies from the PC and, when requested, the
add-on directory. Omit `--addons` to exclude the BMW even when the source
tree includes it. With `--addons`, the prepared tree must already include
the BMW shop model and HUD. The prepared music stream stays paired with
its own playlist index.

## Verify and package

A successful command writes `work/manifest.json` with `complete` set to
`true`. On a conversion failure, check the first error, the named stage
log and the missing paths in the manifest. Start the next run with empty
directories. Never deploy a partial result.

The catalog records the reference hashes. The stock music stream and its
index differ from the historical stream. Sanitized structure padding can
also change physics records and compressed road offsets. The manifest
records which files differ and includes SHA-256 hashes of the actual files.
The tool checks every road entry against its packed spans.

From the integrated executable source tree, pack the merged RomFS with
the release build tool and the devkitPro host utilities.

```powershell
py -3.12 -B build_source.py --pack-romfs C:/stage/work/romfs --output C:/stage/output
```

The SD data tree is now under `output/3ds`. Keep
`UGCareer31/roads30.bin` and `UGCareer31/routes30.bin` together.
`UGData/career50.romfs` must include the base and extra assets. The
executable is built separately. The converter never opens a device or
touches a save profile.
