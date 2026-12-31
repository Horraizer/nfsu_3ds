# New Nintendo 3DS | Status for ports-58

[Install and play](README.md) | [Download UG Builder 58](https://github.com/Horraizer/nfsu_3ds/releases/download/ports-58/UG-Builder-58.zip) | [Builder reference](builder/README.md)

## Builder 58

This kit includes the merged traffic changes for all three platforms.
It updates drag traffic preparation and the simulation before GO, including
events 29 and 78. Timing can still differ from the original games.
The Windows launcher checks for a newer complete release before opening.
Use `Build.cmd --offline` to stay on this edition.

## Traffic in 58

The traffic simulation now accounts for the starting order when setting
up drag races. It advances during the live lead-in and treats an immediate
restart separately. Crossing traffic also uses the next road cell and
the gap along the road when deciding whether to enter a junction.

Use the 3DSX that matches your edition of Underground. Keep the original data
directory together when updating an installation.

The comparison covers race starts. It does not establish identical
traffic throughout a full race or confirm performance on hardware.

## After the finale

In 56, a final win no longer hides the event map when eligible challenges
remain. The first tile, **Retry events**, opens the map with A. Press Up
once from that tile and A to reach the separate **New Game+** confirmation.
When only one action is available, the hub keeps the six-cell layout.

Eligibility still comes from your career progress. Previously won events
stay closed in that career. Use Quick Race to drive a course again.
The menu change leaves event results, rewards and save data rules intact.

## Evidence and open checks

These tests ran in Azahar on December 29, 2026. The release
programs and the diagnostic ARM builds were tested separately.

**Release 56 startup.** The four 3DSX files matched the programs in the
Windows kit. Each ran with the corresponding PC, PS2, GameCube or Xbox
Underground data converted for release 55 with the PS2 Most Wanted donor.
All four finished the three intro clips, loaded the catalog and displayed
the title screen with the A or START prompt. This checked compatibility
with existing converter output. The startup tests stopped at the title.

**Career on ARM.** With PS2 Underground and the PS2 Most Wanted donor,
one fresh profile earned first place in all 139 stages, including the
tournament rounds. The driver used the Integra, Miata and RX-7. The BMW
was available in the data but was never driven in this run. The test
resumed the same profile across 154 launches. A separate cold start from
a copy of the final save confirmed all 139 stages and New Game+ availability
without starting another race.

The diagnostic driver generated controller input. The game simulated
races and determined results. The driver retried races and changed
strategies between attempts. It also handled purchases and progression.
The run skipped rendering and audio output. It checked that requested
movie files were present and nonempty, then acknowledged them without
playing them.

**Retry after the finale.** In a separate ARM test of the career hub at
`0a3b8f0`, we loaded a copy of the save made just before event 111. The
driver finished second in 111, then won 112 and 113. After a cold load,
**Retry events** offered only 111.
The separate **New Game+** confirmation opened and could be cancelled.
Winning the retry added 7,500 in cash and one VAPOR part. Another cold
load preserved the reward and all 15 magazine covers. No events remained
open and **New Game+** was first again.

**Still open.** The automated tests do not establish an uninterrupted
playthrough in the release program, parity with the original game, or
input response, frame pacing and sound on a physical New 3DS. Earlier
instrumented Quick Race starts covered both BMW sources across the four
Underground editions. Long races with those combinations remain unverified.

See [ports-50 history](PROGRESS_50.md) for previous ARM builds, packed
road and RomFS checks, compiler warnings and the early emulator smoke test.

## Windows setup

The kit includes a 3DSX for each Underground edition. Windows still
converts your data and builds a separate RomFS. From the extracted kit
root, install the Python packages for conversion and the optional BMW.

```bat
py -3.12 -m pip install -r Builder/builder/requirements.txt
```

- **For the release kit**, set `DEVKITPRO` to your Windows devkitPro
  directory with 3dsxtool and mkromfs3ds installed. Put CMake, Ninja,
  a native MinGW-w64 C++20 compiler, FFmpeg and LZ4 (`lz4-1.dll`) on PATH.
  Choose short ASCII paths with space for temporary files. Keep
  `Programs/` and `LocalSources/3ds/` intact so the helper can select
  the matching program and tools.
- **To compile the application yourself**, also install devkitARM,
  libctru, Citro2D/3D, picasso and smdhtool. See the
  [application build guide](BUILD_SOURCE.md).

For PC archives, ZIP works directly. ISO and 7z need
7-Zip. Select the complete installed tree, including its data folders.
An installer alone is insufficient.

| Entry point | Purpose |
| --- | --- |
| Kit root `Build.cmd` | Start the local browser interface for the bundled programs |
| Kit `Builder/Build.cmd` | Open the classic desktop window for input checks and SDK settings |
| Source checkout `Web.cmd` | Start the same local helper with the kit layout available |
| Source checkout `Build.cmd` | Open the desktop window for a local source build |

Keep the terminal open. The dashboard talks to a Python helper on
`127.0.0.1`. Opening `index.html` directly skips that helper. Dragging in
an image makes a temporary local copy. The picker reads the original file.
Use the footer button to shut the helper down after the job.

## Where the data comes from

- The builder reads the selected Underground game. It preserves
  edition-specific car geometry, sound and movies. Three clips absent
  from the GameCube source stay absent. Reusing a populated destination
  can accidentally bring back files from another edition.
- Real Xbox checks used an extracted folder. Raw XISO coverage comes
  from synthetic reader fixtures. Other revisions, regions and modded
  data sets remain unverified.
- The optional M3 GTR uses either the verified Most Wanted (2005) HD
  PC installation or a plain PS2 USA Black Edition ISO. Each supplies its
  own mesh, textures and engine sounds. The garage adapter uses the chosen
  Underground edition. If both games come from consoles, you need
  no PC game files.
  The BMW leaves the original career rewards and Supra in place.
- The [builder guide](builder/README.md) lists the supported PC file
  identities. The kit includes port software and conversion tools.
  Your retail data, player profiles and generated game files stay private.

## If a road, grid or profile fails to load

- **Missing RomFS.** Keep `3ds/UGData/career50.romfs` beside the rest of
  the generated UGData files. Launch `3ds/UGCareer50/UGCareer50.3dsx`.
- **A specific road fails.** Check both `roads30.bin` and `routes30.bin`
  in `3ds/UGCareer31/`. The index contains offsets into its matching pack.
  Restore the complete output of one build, including `3ds/SquareData/v2/`.
- **A profile is missing.** Check `sdmc:/3ds/UGCareer/` before creating
  a replacement. Back up that directory separately when changing editions.
  Save migration across editions is unverified.

For a useful report include the console model or emulator version,
Underground edition, optional BMW source, event and round, and the last
visible screen. Remove local file paths from any conversion logs.

## Source map

| Area | Where to look |
| --- | --- |
| Application | [Build from source](BUILD_SOURCE.md), [boot](boot.cpp), [race loop](drive.cpp) |
| Driving and progression | [Controls](drive_input.h), [career flow](race_flow.h), [campaign](campaign.h) |
| Engine | [Simulation](core), [handheld integration](bridge46), [port code](port) |
| Conversion | [Host libraries](host), [data preparation and reuse](sdtools/README.md) |
| Validation | [Packing and road checks](tests50) |

The standalone converter can build the Underground roster without
Most Wanted. Supply `--addons` only for the optional BMW packs. A
finished SD card cannot substitute for the converter's staging directory.

## Credits and licensing

This is an unofficial fan project with no affiliation with EA, Nintendo
or Sony. Need for Speed, its trademarks and the retail content belong to
their respective owners. The project distributes no retail game files.

The movie decoder includes adaptations from FFmpeg n7.1 under
[LGPL 2.1](host/third_party/ffmpeg-LGPL-2.1.txt). The other project
source has no repository-wide license grant.
