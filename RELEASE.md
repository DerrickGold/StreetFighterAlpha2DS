# Street Fighter Alpha 2 DS v0.1.0

**Rough Arcade demo for Nintendo DS and DS Lite.** Play one-on-one against
the CPU on a stock 4 MiB system with sound running on ARM7. Expect pauses,
visual glitches and occasional stops. Versus Mode needs a second controller
and is unsupported. A full Arcade clear has yet to be verified.

## Install and let the DS prepare the graphics

1. Extract **StreetFighterAlpha2DS-v0.1.0.zip**. Copy **StreetFighterAlpha2DS.nds**
   to a writable DLDI-compatible flashcart.
2. Supply your own headerless US SNES ROM as **sfa2.sfc** in the same
   folder. If your launcher omits the folder path, put the ROM at the
   root of the card. Leave **5 MiB free** after copying both files.
3. Keep the DS powered on while it verifies the ROM, extracts stage
   graphics and prepares fighter poses. **The progress bar resets between
   stages.** Allow about a minute, possibly longer on a slower card.
4. Press **Start**, select **Arcade Mode** with **B** and pick a fighter.

The ROM must be 4,194,304 bytes with SHA-256
`910a29f834199c63c22beddc749baba746da9922196a553255deade59f4fc127`.

Keep `sfa2v1.bin` and `sfapos1.bin` at the card root for faster starts.
The game still reads the ROM on every launch. The ZIP excludes all three
files. See [first launch and recovery](README.md#first-launch-and-recovery)
for cache sizes and troubleshooting.

## What was tested

The external-ROM cartridge ran in melonDS with a virtual DLDI card,
4 MiB main RAM, timed ARM9 caches and JIT disabled. Both runs went
through the title and Arcade menus with controller input.

| Run | Result | Fight sample |
| --- | --- | ---: |
| Fresh card, Ryu vs. Dan | Extracted both caches, reached a KO and resumed play in round two | 59.78 FPS |
| Existing caches, Adon vs. Rolento | Skipped extraction and entered combat | 59.73 FPS |

Each sample covers 1,200 game updates during combat. The first game frame
arrived after about 50 seconds of emulated time on a fresh card and 6
seconds on the second boot. Both generated files matched the host output
byte for byte. The host tests also exercised all 361 ordered pose-table
pairs. In-game testing covered the two matchups above.

**This release has not been verified on physical hardware.** Earlier
hardware tests showed frame-rate dips and intermittent display corruption.
Watch for flicker on the world map, health bars, round introductions and
knockouts. Some moves, opponents and endings may still hit missing code.
If play stops, please share a photo of both screens and the last action
you took. Leave ROMs and caches out of bug reports.

## Check the download

Put the extracted player, original ZIP and separate
`StreetFighterAlpha2DS.nds.sha256` in the same directory. On macOS run
`shasum -a 256 -c StreetFighterAlpha2DS.nds.sha256`. On Linux use
`sha256sum -c StreetFighterAlpha2DS.nds.sha256`.

See [credits and license scope](NOTICES.md) for the original code,
third-party components and excluded game material.
