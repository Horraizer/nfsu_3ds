# Development log | ports-50

The source and Windows builder are published together. Use the
[builder instructions](builder/README.md) to create a local installation.
The ports use supplied game data. This round did not change engine
heat accumulation, damage thresholds or the overheat rule.

## New Nintendo 3DS

The source release replaces the earlier upgrade-only installation.
The game can be compiled from source and launched without keeping an
older 3DSX as a resource container. The converter makes the desktop and
handheld data layouts explicit.

- The application includes the race loop, campaign flow, garage, HUD,
  map, music and movie code. The sources include the Citro3D renderer,
  bridge to the shared simulation and the M3 GTR path.
- The host build produces the libraries used by the data converters.
  Preparation covers the base data, opponents, car models, menu,
  Olympic Square and the remaining road and grid data.
- The active SD layout uses a separate career RomFS. Road pages are
  paired with their own directory so compressor output can vary.
  The prepared import path validates the file set before staging.
- This is a New 3DS target with two screens. Stereoscopic rendering
  and Old 3DS performance are outside the tested scope.

## Verification

At 77b3616, the Windows devkitARM build compiled 101 application units.
The integrated import verified 997 SD and RomFS entries. The road packer
read back 5,179 members. The test used PC conversions and a validated grid
cache. At d7b0b0f, a separate grid generation from the PC inputs
completed 601 jobs. All 5,015 members matched the reference after
normalizing alignment padding. A separate run in an isolated, silent Azahar
profile with Vulkan played the intro clips, loaded the catalog and
Skyline model, then reached the title screen. OpenGL stalled during
emulator setup on the same host.

At d7b0b0f, the standalone packer rejected a missing field.bin, truncation,
incorrect bytes and an extra file while leaving an existing archive
intact. A complete pack passed validation of all 967 RomFS members.
This verification runs on the build PC. No console startup scan was added.
To reproduce the checks, see [standalone packing](BUILD_SOURCE.md).

GCC issued a possible array bounds warning at the previous pose write
in bridge46/race_session.cpp. Rival setup rejects more than three rivals
before filling the four slots that include the player. Keep the maximum
field size in the on-device regression run. The smoke test did not play
through every event.

## Building from your PC copies

At 4cc1a2da, the Windows builder tests covered input selection, ambiguous
archives, a console disc, invalid executables and keeping useful conversion
reports after a failure. The same code ships in all three repositories.
Use the test script in builder/ to rerun these checks.

The donor path was exercised with a directory and PC archives. For ISO
coverage, a local test image containing the required installed PC files
was read through 7-Zip. That test does not cover original installer CDs.
The selected Underground files include the loading sprites in GLOBALA.BUN.
An earlier allow-list omitted this bank and the Vita smoke test caught
a failure between the opening movies and title. The current builder
checks the bank before staging the SD tree.

## Independent checks

At 628826d, the source builder ran through the PC conversion with a
validated grid cache, packing and the devkitARM build. The resulting
SD layout reached the title in a second muted Vulkan test. Independent
review covered the source build with a prepared data tree, validation
of the standalone archive and diagnostics after a failed conversion.

The desktop helper build also emitted a possible audio array index
warning. RaceAudioService::start checks the rival count against its
three-engine capacity before filling the arrays. No invalid access was
reproduced. Both this and the pose warning deserve attention if the
roster logic changes.

## What remains to check

No new physical console run was made for this snapshot. There is no
measured FPS improvement claimed here. Recheck saves with a backup,
input response, a complete race and a return to the garage on the target
before relying on a new installation for an extended playthrough.
