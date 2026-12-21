# Street Fighter Alpha 2 DS

A local, one-player static recompilation for a stock 4 MiB Nintendo DS. Arcade now supports character selection, live fights, knockouts, scoring, subsequent rounds and advancing to the next opponent in tested matches. The lower screen shows diagnostics. This is a development build with partial coverage.

## Try the build

Copy `build/game/StreetFighterAlpha2DS.nds` and your headerless US dump named `sfa2.sfc` into the same folder on a DLDI-capable flashcart. The loader also checks `fat:/sfa2.sfc`. Use the D-pad, Start, Select and A/B/X/Y/L/R. Choose Arcade. Versus expects a second controller, which the port does not provide.

The ROM must be 4,194,304 bytes with SHA-256 `910a29f834199c63c22beddc749baba746da9922196a553255deade59f4fc127`. Keep the ROM and generated files local. The regular NDS uses an external ROM. The optional test NDS contains a complete copy.

### First launch

Keep at least 5 MiB free on the flashcart. The top screen shows ROM verification and two setup bars. Keep the console powered on while it prepares graphics. The lower screen explains first-time setup. The emulator took about 45 seconds to produce the caches using a simulated write target. Flashcart speeds will differ.

The game writes two local files at the root of the card and reuses them on later boots.

| File | Size in bytes | Contents |
| --- | ---: | --- |
| `sfa2v1.bin` | 1,230,336 | Raw, sector-aligned graphics for known transfers |
| `sfapos1.bin` | 3,074,048 | All fighter pose tables, using LZ10 where smaller |

Only the selected fighters load into memory at round setup. Their complete tables include moves a replay may never use. Smaller pairs expand fully before the fight. Larger pairs stay in memory as individually accessible blocks that the DS BIOS can expand on demand. The general graphics cache remains separate.

The game retries interrupted files marked by its own writer. Missing storage or a bad cache falls back to the live decoder. To regenerate a damaged cache, remove only the affected generated file with the console off. Keep both cache files and all private test cartridges local. The regular build ships no ROM or graphics packs.

## Build and verify

Put `sfa2.sfc` in this directory. The scripts use BlocksDS with Wonderful, Go, Python 3, a host C compiler, make, patch and shasum. Use the updated working trees of `../snesrecomp-go` and `../snesrecomp-nds` for the shared optimizations and expanded ROM cache. The private patch fallback supports the earlier pair `b30ee72e0fd0` and `cf85b2ed17b5` for the playable build. Override their locations with `SNESRECOMP_GO` and `SNESDS_ROOT`.

```sh
sh tools/build.sh
sh tools/test.sh
```

For a private emulator run, build the test image under `build/private/test.nds`. It embeds the ROM and temporary cache data to simulate a warm flashcart. An ordinary build skips this step. The smoke test uses `../melonDS-bigram/build-core/melonds-stock` or the path passed to `--runner`, with 4 MiB RAM, timed ARM9 cache and JIT disabled.

```sh
EMBED_ROM=1 sh tools/build.sh
python3 tools/smoke.py
python3 tools/smoke.py --profile-fight --check-resident --fighter ryu --frames 5350 --out build/profile-ryu
python3 tools/smoke.py --rounds --out build/rounds
python3 tools/smoke.py --results --out build/results
python3 tools/smoke.py --rematch --fighter ryu --out build/rematch
python3 tools/smoke.py --idle-regression --out build/idle
```

By default the runner feeds `tests/arcade.csv` at guest frame boundaries and writes a screenshot, trace and log under `build/smoke/`. It checks the fight task, frame progress, NMIs and decompressions. The default run allows 7,000 display frames. The longer checks allow 10,500 for the second round, 16,500 for Continue and 20,900 for accepting Continue and getting back into combat. The rematch test uses `tests/continue.csv`. It checks the Arcade task at WRAM $C8–CB, including at least 100 live guest frames after the rematch starts. An animated KO screen can otherwise look like a pass.

For more controller inputs, run `python3 tests/replays.py` and try `python3 tools/smoke.py --keys build/replays/ken.csv --frames 16000 --rounds`. The generator writes inputs for all 18 visible character slots. Files for Ryu, Ken, Chun-Li and Charlie use their names. Other files use zero-based row and column. For example, `python3 tools/smoke.py --keys build/replays/grid01.csv --fighter adon --frames 10800 --out build/adon` checks the player ID at $07A2 in live combat. Use the following table to select the remaining inputs.

| Row | 0 | 1 | 2 | 3 | 4 |
| --- | --- | --- | --- | --- | --- |
| 0 | ryu | adon | chun-li | guy | ken |
| 1 | dhalsim | gen | sakura | rolento | zangief |
| 2 | charlie | birdie | rose | katana | sagat |
| 3 | | akuma | m-bison | dan | |

Timings and opponents can vary between builds. Use `tests/pause.csv` for pause and resume. The `tests/options.csv` input is for manual menu inspection in the runner and does not enter a fight. Use `--idle` for a short attract-mode check. The 22,000-refresh `--idle-regression` run checks for a fresh audio upload, sustained CPU combat and new graphics transfers past the old stall at guest frame 12,152.

Use `python3 tools/hitches.py build/rematch/guest.csv` to list the timed run’s gaps of at least 30 refreshes, the guest states and the cache counter changes. Use `python3 tools/compare_replays.py OLD/guest.csv NEW/guest.csv` to check inputs and WRAM hashes and compare transition delays over the common portion of two timed runs.

A full regeneration is required after changing configuration, toolchain, patches or generated code. Use `sh tools/build.sh --relink` only for local C edits with an existing generation.

## How the port works

* The build uses the shared compiler, runtime and DS adapter. It applies game-specific patches to private copies under `build/`. The game reads a paged cartridge and a separate 144 KiB file of packed instructions. The bank map supports the observed reset windows. Unexpected remaps and unsupported compressed DMA modes stop with diagnostics.
* The bank configuration combines observed entry points and register widths with table targets. `tools/tasks.py` checks the generated scheduler layout before binding the stack-switching returns. The port resumes tasks around NMI and raster IRQs. `port/continuations.h` keeps indirect returns used by scoring, stage initialization and results. The port opts into shared HDMA updates when raster IRQs change $420C. The DS adapter also provides boot progress callbacks and fixed ROM cache limits. The port supplies the loading screen and the fighter storage layout.
* `recomp/promote.txt` prioritizes routines from a 1,699-frame fight profile. The promotion budget in `tools/regen.sh` leaves space for additional attack, reaction, stage and menu code.
* `chip/sdd1.c` implements the [S-DD1 decoding algorithm described by Andreas Naive](https://wiki.superfamicom.org/s-dd1). The decoder streams through small buffers to VRAM or WRAM. A 24 KiB circular cache retains up to 48 decoded blocks of at most 4 KiB, keyed by physical offset and output length.
* ARM7 runs the SPC driver. The bank C7 upload helpers require real acknowledgements and batch the remaining payload into audio RAM. If the driver clears the initial request during a restart, the port checks the heartbeat and can resend the command once before sending any data. ARM7 handles up to 32 polls per request and stops as soon as the requested value matches or changes. Build with `SFA_SCALAR_POLLS=1` to disable batched polling while keeping the retry. Set `SFA_PACKET_REFERENCE=1` when building to compare against the packet handshake path.

## Validation and remaining work

The host tests exercise SPC restart handling, port polling on both processors, timing against scalar reads, the compiler’s loop recognition, cartridge mapping, all 16 synthetic S-DD1 header modes, failed reads and cache keys. To compare additional local Snes9x traces, pass their directories to `sh tools/test.sh`. Each directory needs `dma.txt` with frame, PC, source, hexadecimal physical offset and decimal output length per line, plus `decoded.dat` with the corresponding concatenated output. Four local captures matched byte for byte with and without caching across 7,539 transfers and 11,531,830 output bytes. The cache served 5,376 requests.

`tests/registry.py` checks 206 required address and CPU-width combinations after pruning, including the 20 stage setup and rendering table slots. This checks that the routines exist. Arcade playtesting covers a subset of fights. Additional paths were located in reference emulator runs with forced stage selections and shortened fights. The DS replays only supply controller input.

Run `sh tools/generic-ir.sh` to build with the shared guest `-O2` profile and command, sprite and frame shortcuts disabled. Use a compiler with `promote-loop-records` and promoted `beam-polls` support. The script writes `build/generic-ir/StreetFighterAlpha2DS.nds` separately and keeps the usual ARM7, graphics cache, placement and display settings. The ordinary build still uses gameplay HLE. In the timed emulator the generic build used 3.39% more ARM9 cycles for Ryu and 0.57% more for Adon than HLE built with the same profile. See the [engineering notes](docs/UPSTREAM-NOTES.md#beam-polling-and-command-dispatch) for replay controls and hardware caveats.

Run `sh tools/baseline.sh` to build and profile the shared compiler without the port’s combat shortcuts, custom ITCM list or storage and video overrides. The script keeps the boot, cartridge, graphics and audio integration in place. It uses a fresh private directory under `build/` and leaves your playable image alone. Use `SFA_SCALAR_POLLS=1 sh tools/baseline.sh` to compare scalar audio waits.

The previous ROM-cache build measured 53–57 FPS on hardware, with intermittent graphics corruption. The buffered build needs a fresh hardware test. Keep the existing cache files. To repeat the playable Arcade check on a private emulator build, run the following commands with a fresh output directory.

```sh
python3 tests/replays.py
python3 tools/smoke.py --keys build/replays/arcade-b.csv --fighter ryu --profile-fight --fight-start 2297 --rounds --frames 7300 --out build/arcade-b
```

Start advances the title. Repeated B presses select Arcade and Ryu. The replay moves and attacks against Dan and verifies a KO and a playable second round. The timed 4 MiB interpreter measured 59.83 FPS in the 1,200-interval fight window. The map took 133 refreshes and first-round setup took 562. The same build ran Adon versus Zangief at 59.78 FPS. Flashcart latency and physical display behavior can differ.

The two active pose tables remain resident. The ROM cache can borrow 96 KiB of idle palette memory for 168 KiB total. Compatible scenes keep scroll and layer-enable tables on alternating pages of main background VRAM. The ARM7 groups consecutive live polls when it can prove no intermediate observation changes.

The lower screen shows **IO** for the percentage of time reading ROM pages, **IRQ** for late VBlank starts and **DMA** for late uploads in the reporting interval. **Lost** counts missing scanline DMA channels at VBlank, modulo 1000. To isolate the changes, use `SFA_LOCAL_RASTER=0 sh tools/build.sh` or `SFA_LIVE_BURST=0 sh tools/build.sh`. The wider `SFA_STORAGE_GUARD=0` switch disables the port’s storage, staging and display overrides.

All 361 ordered pose-table pairs passed the host checks. The stock link left 323,716 bytes free against a 309,327-byte boot estimate. The 14,389-byte margin is a forecast. See the [engineering notes](docs/UPSTREAM-NOTES.md) for the shared baseline, timing, display comparisons and remaining issues. Selected captures from the B-button replay are in the ignored `screenshots/arcade-b/` directory.

All 18 selectable fighters entered combat in separate fast diagnostic runs before this optimization pass. The local results are in `build/verification/title/roster.csv`. Earlier development runs also reached the next CPU opponent after winning. The updated build passed the former attract-mode stall at guest frame 12,152. A separate fast run reached 30,379 guest frames with four recovered starts.

In the earlier audio pass, the gap into round one fell from 252 to 82 DS refreshes, the gap into round two from 215 to 74 and the gap into the rematch from 200 to 70. These are individual pauses at the transition boundaries. Loading still occurs elsewhere in each sequence.

The generation covers 11 banks and 4,832 variants from 4,146 configured entries. It still reports 574 unresolved indirect sites and 479 stub markers. Some sites resolve through live dispatch, but untested attacks, characters, modes and endings may halt. Record the frame, source, target, X register and M/X flags on the diagnostic screen. A full Arcade clear, all matchups, flashcart timing and ARM7 audio quality on hardware remain unverified. The top of the Options title is clipped.

## Local capture notes

The ignored `screenshots/rounds/` directory contains selected unscaled 256×384 PNGs from emulator tests. Each shows the gameplay screen above the diagnostic screen. For a new capture, set `--frames` and a fresh `--out` directory. The runner writes `end.png` before the progress checks.
