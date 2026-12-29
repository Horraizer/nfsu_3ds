# New 3DS application build

Build on Windows using Python 3.8 or newer and devkitPro for 3DS. The SDK
must provide devkitARM with C++20 support, libctru, Citro2D, Citro3D,
picasso, smdhtool, 3dsxtool and mkromfs3ds. Use a native Windows path for
DEVKITPRO or pass --devkitpro with the SDK directory. The script also
checks for the compiler on PATH and the standard Windows SDK location.

## Build the game

Run from this source directory in PowerShell. Use a separate output directory
outside the original installation. The PC files are opened read-only.

~~~powershell
$env:DEVKITPRO = 'C:/devkitPro'
$pc = 'D:/Games/Underground'
python -B build_source.py --pc $pc --output out
~~~

This builds out/UGCareer50.3dsx with the normal launcher and controller input.
Use --jobs 2 for less parallel compilation. The script builds in a fresh
temporary folder and replaces the output only after validating the 3DSX
header, title, game paths and absence of probe and legacy launch paths.

The supported PC 1.4 USA inputs are Global/GLOBALB.BUN and Global/INGAMEB.BUN.
The builder verifies their SHA-256 identities and derives menu and car record
offsets. At runtime the app reads these banks from the SD data. No menu
payload, packed roads, audio clips, old executable or previous object files
are required in the source directory.

## Prepare the SD data separately

Use the SD data builder to generate a merged RomFS tree and the loose files
under 3ds. If the SD builder already created 3ds/UGData/career50.romfs,
skip the archive step. Otherwise, given a merged tree at work/romfs, run

~~~powershell
python -B build_source.py --pack-romfs work/romfs --output sd
~~~

The archive root must contain Global, Languages, shop, marks, Sound,
styles.bin, cue32.bin, uv33.bin and the other converted game resources.
The packer checks the file set and sizes against sdtools/catalog.tsv.
For an Underground-only build, omit --addons during SD preparation and
use the same pack command. The optional M3 GTR files Addons/M3GTR.audio.bin,
hud-M3GTR.bin and shop/M3GTR/cars.bin must be all present or all absent.
All other RomFS members remain required.

The packer checks SHA-256 for every member of the temporary archive against the
reference or rebuilt identity before replacing an existing archive. These
checks run on the host. This command does not convert raw PC assets.

To test rejection of missing, unexpected and corrupted members and verify a
complete archive, pass a prepared tree and an existing scratch directory.
The test uses a temporary copy and leaves the prepared data untouched.
Supply a tree with the BMW to exercise both valid variants and every
partial combination of the optional files.

~~~powershell
python -B tests50/pack_romfs.py work/romfs scratch
~~~

Install the following together. Keep existing profiles and options intact.

- 3ds/UGCareer50/UGCareer50.3dsx from the executable build
- 3ds/UGData/career50.romfs and the other 3ds/UGData files
- 3ds/SquareData/v2 with the prepared world, vehicle and music data
- 3ds/UGCareer31/roads30.bin and its matching routes30.bin

No earlier 3DSX is needed. Road compression can move page offsets between
builds. Keep both road files from the same SD build. The index starts with
three little-endian uint32 values (0x30335255, archive size, member count).
Each entry then gives length, table offset and part count as uint32 in the
sorted order of port/routes30.inc. A missing index selects the compiled
directory for the original road layout. A present malformed index fails.
An optional --routes work/routes30.inc on the game build updates the
compiled fallback using the data builder's text index.

## Source set and clean rebuild

sources.txt lists the C++ and assembly translation units in link order.
includes.txt lists all game headers, inline definitions, the crowd decoder
included in opening.cpp, and the three vertex shader sources. The script
assembles each shader with picasso and links the resulting code through
shaders/shader.s. It creates the launcher icon procedurally.

The shared C++ sources are from the port at
f9bd9d7ff5de2a58cddedfc94624a530b519b00f with the ARM11 variations used by
the earlier New 3DS build. core/include/nfsu/shader_manifest.h contains the
C++ vertex layout declarations from the shared shader manifests. The bridge,
drive loop and platform headers retain the gameplay implementation from
13db9f41465e91af12ce9cc7c1a03107d116107a. The port directory contains
handheld render, streaming and layout helpers. The build reads only the
listed text sources, the two PC banks and the installed SDK.

To stage just this source set in a new directory and rebuild from there, run

~~~powershell
python -B build_source.py --export-source --output clean
python -B clean/build_source.py --pc $pc --output second
Get-FileHash out/UGCareer50.3dsx, second/UGCareer50.3dsx
~~~

Executable validation cannot establish runtime behavior on hardware. Test
opening, profile load, menu, a race with a packed road, countdown audio and
a return to the garage with the matching SD set.
