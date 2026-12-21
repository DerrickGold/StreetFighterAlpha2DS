# Lessons for snesrecomp-go and snesrecomp-nds

This log keeps cartridge details, traces and policy with the port. The first section records the changes now in the shared working trees. Older sections describe the original experiments and the private patches needed with earlier checkouts.

## Beam polling and command dispatch

Starting points were snesrecomp-go `75de69b` and StreetFighterAlpha2DS `7f41193`. All shared changes are in snesrecomp-go. The port still supplies the mapper, ARM7 audio, task scheduler and graphics cache. Its frame patch detects the generated poll and only inserts the old controller wait with earlier compilers. The generic link has none of the four gameplay HLE functions. The comparison HLE link has `SfaCommandMiss`, `SfaSprites` and `SfaEmptyProjectiles`. Both use the new poll.

* Compact shipping `-O2` and `-O3` enable `beam-polls`. The compiler proves a byte load of HVBJOY, a shift into carry and a taken branch back to the load. The runtime checks the actual bank and observers, charges skipped accesses and stops before the next possible status change. At C0:020C this replaces the port's busy wait. In the Ryu profile the beam-position updates dropped from 73 to 22 per frame. Use `-fno-beam-polls` to turn the pass off.
* With `promote-dispatch` the predicted handler can combine three to eight consecutive indexed direct-page zero stores under one bounds check. At C6:105C four word stores share a guard. A miss resumes at the first store. A separate runtime fast path reads an available lower-half HiROM jump-table word with one non-faulting peek. It keeps the live target check and falls back to the original bank-wrapped bus reads. A direct pager word-read trial took 947,238 and 982,380 cycles, so the resident peek stayed.

### Matched fight results

Modeled ARM9 cycles per guest frame in the timed 4 MiB interpreter, with JIT disabled. Each sample covers 1,200 intervals in Arcade mode, starting at guest 2,297 for the B-button route and 3,500 for the adjusted Adon replay. The isolated experiments below use the previous generic build as their starting point.

| Build | Ryu vs Dan | Adon vs Zangief |
| --- | ---: | ---: |
| Original compiler control | 1,058,541 | 1,073,952 |
| Previous generic | 960,269 | 998,462 |
| Beam polling only | 949,115 | 991,280 |
| Dispatch changes only | 953,902 | 991,433 |
| Combined generic | 944,448 | 981,534 |
| HLE rebuilt with the same compiler | 913,490 | 975,999 |

The combined build saved 15,821 and 16,928 cycles per frame over the previous generic build. It used 3.39% and 0.57% more cycles than the fresh HLE build, recovering 78.66% and 94.35% of the original control-to-current-HLE gap. HLE itself got slightly slower in these runs. Against the fixed previous HLE reference the new gaps are 3.63% and 1.03%.

Both generic fights took 1,201 refreshes (59.78 FPS). HLE took 1,200 and 1,201. First round setup took 561 and 609 refreshes for generic versus 571 and 618 for HLE. Requested input, sampled pads and WRAM hashes matched the fresh HLE reference for all 6,759 and 5,808 common guest entries. Ryu passed KO and reached round two. All 1,201 and 1,202 changed top images in the fight windows matched in order with no phase adjustment. Physical hardware and SD latency still need testing.

For the next pass, measure the sprite loop at C0:5C93 together with its ROM helpers. The hot generated piece alone cost about 20.6k and 21.9k cycles per frame. The two resident peek helpers together cost about 7.6k and 9.0k more per frame across the whole generic program than in HLE. These are symbol costs. They cannot be added as an estimate of recoverable time, since HLE does work in separate functions. Also investigate early exits for the empty scans at C0:AE7A and C0:B12A.

### Local comparison builds

Run `sh tools/generic-ir.sh` for the generic external-ROM cartridge. The estimated boot heap margin is 11,765 bytes with 28,952 ITCM bytes used. The ordinary `build/game/` image is unchanged. The previous generic image is in `build/generic-ir/beam-dispatch/previous/`. The new reference HLE image and replay profiles are under `build/generic-ir/beam-dispatch/`. Recheck both local comparisons from the project root with the commands below.

```sh
d=build/generic-ir
r="$d/beam-dispatch"
python3 tools/compare_ir.py "$d/control-b" "$r/generic/b" "$r/hle/b"
python3 tools/compare_ir.py "$d/shift-baseline" "$r/generic/adon" "$r/hle/adon"
```

## Loop analysis and optimization levels

The starting commits were snesrecomp-go `eaf3b2a` and StreetFighterAlpha2DS `25344b2`. Guest `-O2` now includes dispatch, leaf inlining, resident records and `promote-loop-records`. Guest `-O3` adds guarded returns. Lower levels and size profiles keep their previous defaults. All switches accept individual overrides. The port selects `-O2` and no longer names the promotion passes. The HLE and generic builds retain their original promotion budgets and the same list of prioritized routines.

Both sprite loops qualify for the compiler's new pass. Each path back to the helper advances a 16-bit index by four, preserves the bank and leaves the ROM mapping intact. The compiler can copy eight consecutive records with one non-faulting 32-byte peek. It checks unchanged index bounds, alignment and excluded ranges together on entry to the inline helper. A failed guard or unavailable window invokes the original helper before any of the helper's guest effects. This preserves the original per-block exits and guest stack writes. Inlining the helper's flag stores also lets the C compiler remove ones the caller overwrites. All address and character details stay here in the port.

### Matched Arcade profiles

These are modeled ARM9 cycles per guest frame over 1,200 fight intervals in the timed stock 4 MiB interpreter. Each row uses the B-button Arcade replay through the second round for Ryu and the same adjusted X release at guest 3,500 for Adon. The generic builds keep ARM7 audio, mapper, task handling, graphics caches, video and ITCM placement. They omit the command, sprite and frame shortcuts. The linked symbols confirm all four gameplay helpers are absent from the generic cartridge and present in HLE.

| Build | Ryu vs Dan | Adon vs Zangief |
| --- | ---: | ---: |
| Original compiler control without HLE | 1,058,541 | 1,073,952 |
| Generic checkpoint | 976,183 | 1,015,259 |
| Batched resident reads only, added to checkpoint | 969,649 | 1,011,964 |
| New generic -O2 including combined guards and inline flag stores | 960,269 | 998,462 |
| Original HLE reference | 915,227 | 973,882 |
| HLE rebuilt with new -O2 | 911,378 | 971,520 |

The final pass saved 15,914 and 16,797 cycles per frame over the generic checkpoint. Against the original HLE target the share of the initial gap recovered rose from 57.47% to 68.57% for Ryu and from 58.65% to 75.44% for Adon. With both builds on current -O2, the generic build used 5.36% and 2.77% more cycles than HLE. The remaining gaps were 48,891 and 26,942 cycles per guest frame. For the next investigation, compare the cost of beam-position reads and command dispatch across the same builds before adding more sprite-specific work.

Ryu took 1,200 display refreshes in both builds (59.83 FPS). Adon took 1,202 with generic code (59.73 FPS) and 1,201 with HLE (59.78 FPS). The generic Ryu map took 133 refreshes and first setup took 562, compared with 133 and 561 for rebuilt HLE. Adon setup took 613 versus 609. The two generic windows served two and zero graphics pack reads, with zero live decodes. Hardware frame pacing and flashcart latency still need testing.

The two current builds matched requested keys, sampled pad and WRAM hashes for all 6,783 common Ryu guest entries and 5,832 Adon entries. All 1,201 and 1,202 changed fight images matched in order. Ryu reached combat, KO, scoring, setup and live round two at guests 2,297, 4,898, 5,382, 5,517 and 5,708. Compared with the original HLE reference the generic build showed a different loading image at guest 0 and one fewer changed image at guest 1. After guest 1 all 5,822 and 4,957 common changed images matched in order.

### Local artifacts and reproduction

The previous generic cartridge is archived in `build/generic-ir/beam-dispatch/previous/`. Its SHA-256 is `0c84dc8ef7394b242f6f29b8d493280c461e708ce69700ab6fc99665935c5910`. The estimated boot margin is 12,245 bytes and ITCM use is 28,952 bytes. The ordinary image under `build/game/` was left intact. The fresh HLE reference is in `build/generic-ir/loop/hle/`. Keep private test images and prepared assets local.

At the loop-analysis checkpoint, for an isolated comparison with the previous generic pass set, add `-fno-promote-loop-records` to the generic regeneration command. To reproduce the original compiler control on the new compiler, also disable dispatch, leaves and records with `-fno-promote-dispatch -fno-promote-leaves -fno-promote-records` and use the previous scalar overrides below. Use the earlier replay commands with the adjusted Adon CSV and 6,400 display frames. Compare the local saved profiles from the project root with these commands.

```sh
d=build/generic-ir
python3 tools/compare_ir.py "$d/control-b" "$d/loop/generic/b" "$d/loop/hle/b"
python3 tools/compare_ir.py "$d/shift-baseline" "$d/loop/generic/adon" "$d/loop/hle/adon"
```

## Generic promotion versus gameplay HLE

The following measurements and build commands describe the earlier opt-in checkpoint.

The controls use the same stock 4 MiB DS, ARM7 audio, active fighter tables, 72 KiB ROM pager with raster scratch, video and ITCM configuration. The cartridge mapper, S-DD1, task resumption and graphics caches still belong to this port. For every generic row, the command, sprite and frame replacements are all disabled. The HLE row uses the ordinary build with those three groups enabled. The earlier broad baseline below also changed DS configuration, so it answers a different question.

The timed interpreter runs with caches and an already prepared graphics pack. Each cell gives modeled ARM9 cycles per guest frame followed by display refreshes for 1,200 guest intervals. Sum the model column of the full ARM9 profile/sites.csv and divide by 1,200. This includes adapter and idle work. A refresh-limited FPS result can hide considerable differences in available CPU time. Flashcart latency, physical display artifacts and hardware FPS still require a DS test.

| Build | Ryu vs Dan, 2297–3497 | Adon vs Zangief, 3500–4700 |
| --- | ---: | ---: |
| Existing compiler, no gameplay HLE | 1,058,541 / 1,206 | 1,073,976 / 1,207 |
| Dispatch only | 1,023,481 / 1,202 | 1,061,284 / 1,204 |
| Inline leaves only | 1,056,000 / 1,205 | 1,075,348 / 1,207 |
| Dispatch, inline leaves and leaf ROM spans | 992,880 / 1,201 | 1,031,916 / 1,202 |
| Same, plus guarded returns | 998,837 / 1,201 | 1,039,745 / 1,202 |
| All above plus caller reuse | 980,452 / 1,200 | 1,020,947 / 1,202 |
| Dispatch, inline leaves and ROM spans with caller reuse | 976,183 / 1,200 | 1,015,347 / 1,202 |
| Gameplay HLE | 915,227 / 1,200 | 973,810 / 1,201 |

### What the compiler found

1. Eight command tails converge on a small indexed dispatcher. The forced list already uses 10,420 instructions after sharing despite a nominal 9,000 budget. A 10,434 limit lets the planner refill 14 slots with one more routine. Raising the limit alone produced identical generated code. The compiler found three sites where it can predict selector zero, check the live pointer and use the normal transfer on a miss.
2. Ordinary balanced calls already avoid activation records. Nine calls in loops could inline a small leaf while keeping guest stack writes and required unwind paths. A separate experiment guarded eight short routes to RTS through local operations and proven RAM reads. The guards are independently selectable with `-fpromote-returns`. Measure them separately because misses repeat work and code layout also changes.
3. Overlapping reads with the same bank and index can share a resident ROM span of at most eight bytes. Five reads in the sprite callers can reuse the leaf's snapshot. The compiler stops at possible changes to the index, bank or mapping. Cold pages and device reads retain ordinary access behavior.

The three switches in `tools/regen.sh` enable dispatch, leaves and records. Guarded returns cost another 4,269 and 5,600 modeled cycles per frame with caller reuse, so this build leaves them off. The earlier isolated leaf result also argues for measuring combinations on the linked image. In the final build the Ryu map and first setup took 132 and 561 refreshes. Adon setup took 617. Both combat windows loaded 34 and 19 ROM pages respectively, served two and zero graphics pack reads, and decoded no graphics live. Ryu needed four packed instruction loads compared with two for HLE. Adon needed zero on both.

### Replay checks and timing caveat

Start then repeated B presses enter Arcade with Ryu. The first fight, KO, scoring, setup and live round two occurred at guests 2,297, 4,898, 5,382, 5,517 and 5,708. All 6,689 shared guest entries matched HLE on requested keys, sampled pad and WRAM. All 5,828 changed top images matched in order across the common run, including 1,201 in the profile window. Ryu recovered 57.47% of the cycle gap and used 6.66% more cycles than HLE at the same 59.83 FPS.

The sweep above keeps the original grid01 replay. All 4,921 common changed Adon images matched, including 1,202 in the fight window. The final generic build sampled the X release at 3,501 while HLE still saw X pressed for that guest. WRAM hashes diverged from 3,502 through 3,546. To compare identical sampled inputs, move only the line `3501,16` to `3500,16` in a copy of grid01.csv and use the copy for all three builds with 6,400 display frames.

On that adjusted Adon replay, all three builds matched for 5,808 common entries. The final generic build and HLE matched for 5,830 entries and all 1,202 changed fight images. The full common run took ten more refreshes with generic code, including one extra refresh in combat. These are the matched results.

```text
control     1,073,952 ARM9 cycles/frame   1207 refreshes   59.48 FPS
generic     1,015,259 ARM9 cycles/frame   1202 refreshes   59.73 FPS
hle           973,882 ARM9 cycles/frame   1201 refreshes   59.78 FPS
Generic cycle change vs control -5.47%, vs HLE +4.25%
Share of control-to-HLE cycle gap recovered 58.65%
```

The three-pass hardware cartridge has SHA-256 `68a2774dcdd926934419efac0b146a0b8dcdb6373ae5f055a9350f64522e5b67` and one 147,456-byte instruction file in NitroFS. It matches the external image from the test build byte for byte. The private images also match each other. The linker estimates 320,836 free bytes against 309,327 needed at boot, leaving 11,509 bytes. ITCM use is 28,952 bytes. The ordinary HLE cartridge remains the default and has a larger boot margin.

The next compiler investigation should compare the generated sprite loop at $C0:5C93 with the sprite shortcut. Its prominent generated body alone accounts for 24,686 and 26,219 cycles per guest frame. Check whether loop-invariant address guards and flag materialization can move out of the loop. Open-call handling still costs 44,863 and 37,741 cycles, close to the HLE reference's 43,542 and 37,679. The largest symbol, SnesDs_VideoHwPrepare, is also similar on both builds. These are exclusive symbol costs, so none alone measures the full savings available.

### Reproduce the comparison

Run `sh tools/generic-ir.sh` with the matching shared compiler and runtime. The external cartridge goes to `build/generic-ir/StreetFighterAlpha2DS.nds`. The normal HLE build stays in `build/game/`. For profiling, set `EMBED_ROM=1` and keep the printed trial directory private. Set RUNNER to the absolute path of the timed stock interpreter before changing into that directory.

```sh
python3 tests/replays.py
python3 tools/smoke.py --runner "$RUNNER" --keys build/replays/arcade-b.csv --fighter ryu --profile-fight --fight-start 2297 --rounds --frames 7400 --out build/b
python3 tools/smoke.py --runner "$RUNNER" --keys build/replays/grid01.csv --fighter adon --profile-fight --check-resident --fight-start 3500 --frames 6500 --out build/adon
```

For a same-settings control in another fresh project copy, use `EMBED_ROM=1 SFA_SCALAR_COMMANDS=1 SFA_SCALAR_SPRITES=1 SFA_SCALAR_FRAME=1 sh tools/build.sh`. For HLE use `EMBED_ROM=1 sh tools/build.sh` with no scalar overrides. Repeat the two commands after generating replays. Compare guest.csv files with `tools/compare_replays.py --fight-screen --fight-start` and the corresponding start frame. The local comparison data is under `build/generic-ir/` and the HLE reference is in `build/shared-runtime/`.

Run `python3 tools/compare_ir.py CONTROL GENERIC HLE` with three replay directories for the same route. The tool checks profile boundaries, input, WRAM and changed fight images before computing cycle differences. It refuses the original Adon comparison at guest 3,501. Use the adjusted replay for the three-way measurement.

## Shared raster IRQ, ROM pager and boot interfaces

The C runtime in snesrecomp-go now offers `SR_PPU_SCANOUT_IRQ_HDMA`. The adapter opts in when the header supports it. After each visible raster callback the runner samples the final $420C mask, applies suppression, and starts added channels on the next line. A retained channel keeps its direct or indirect cursor. A finished table stays retired until the mask disables and re-enables it. The default still samples at line zero. This models the port's callback boundaries. It cannot observe two writes that cancel each other inside a callback.

The DS adapter now accepts `SNESDS_ROM_PRIMARY_BYTES` and `SNESDS_ROM_SECONDARY_BYTES`. This port assigns the pager 72 KiB and zero bytes respectively. The two fighter tables use the remaining 120 KiB and 256 KiB plus VRAM. The allocator and the pager compile with the same limits. Optional loading callbacks report startup, cumulative ROM verification bytes and boot success or failure. Graphics, progress policy, S-DD1, the mapping, game scheduler and fighter selection all stay here. The legacy patches still apply to the original pinned trees. Only patch application was checked for those revisions in this pass.

Run the B-button replay below and the Adon control with `--keys build/replays/grid01.csv --fighter adon --profile-fight --check-resident --fight-start 3500 --frames 6350`. Compare against `build/arcade-b-verified` and `build/buffered-adon` using `tools/compare_replays.py --fight-screen` and the corresponding fight start. The private evidence for this pass is in `build/shared-runtime/`.

| Timed 4 MiB interpreter | Ryu versus Dan | Adon versus Zangief |
| --- | ---: | ---: |
| Matching requested and sampled inputs and WRAM hashes | 6,689 | 5,789 |
| Matching changed top images in the fight window | 1,201 | 1,202 |
| Display refreshes over 1,200 fight intervals | 1,200 | 1,201 |
| Guest FPS | 59.83 | 59.78 |
| ROM page loads in the window | 34 | 19 |
| Graphics pack reads in the window | 2 | 0 |
| Live graphics decodes in the window | 0 | 0 |

The B route reached combat, KO, scoring, the next setup and live round two at guests 2,297, 4,898, 5,382, 5,517 and 5,708. Compared with the previous buffered build, map and first setup each took one extra refresh, at 133 and 562. The common B replay saved zero refreshes overall. The changed-image sequences on both routes differed twice at startup and once during stage setup. Captures of the latter showed background differences on rows 133–182 at guest count 1,982 for Ryu and 144–190 at 3,129 for Adon. Both differences cleared on the next changed image. The emulator cannot rule out intermittent display faults or card latency on hardware.

The rebuilt external and private cartridges each matched their tested counterparts byte for byte. The external cartridge SHA-256 is `912049ef23029f42455ec074d113703635f5de6f20ccbddcb6fca5e53603445e`. NitroFS contains one 147,456-byte packed instruction file. The link estimates a 14,389-byte boot margin and uses 28,952 bytes of ITCM. The host suite checked all 361 pose pairings. Shared checks include the standard and headless ABI tests with optional line clocks, storage variants, guard bytes on reserved RAM, verification progress and rejection of mismatched ROMs.

### Original compiler experiment plan

The current profiles attribute 43,542 and 37,679 modeled ARM9 cycles per frame to `sr_promoted_call_open` and 34,919 and 65,431 to `sr_compact_run` for Ryu and Adon respectively. These counts cover only instructions in each symbol. Sum the model column of `profile/sites.csv` inside each symbol range from `symbols.txt` and divide by 1,200. The largest individual symbol on both routes was `SnesDs_VideoHwPrepare` at 90,879 and 72,413 cycles per frame.

First compare a proven constant dispatch target and a guarded early return with the existing command shortcut disabled. Then evaluate a cheaper activation for balanced leaf calls. Preserve guest stack writes and flags, and restore full state before any side exit. Keep dynamic selectors, unknown widths and observable hooks on the general path. Use both matchups because compact execution cost differs substantially. The IR ideas below still require isolated measurements.

## Buffered scanline controls and active Arcade replay

Hardware on the previous ROM-cache build ranged from 53 to 57 FPS. Reports of displaced health bars, flicker around round text and damage near the top of the world map prompted a new test of the playable route. The issue was intermittent on hardware and was not reproduced reliably in the emulator.

Run `python3 tests/replays.py` followed by the command below on an embedded test build. Give the profile a fresh directory. The replay sends Start at the title, taps DS B every 12 guest frames through the Arcade menus, and then moves and attacks. The first round ended in a KO and the second round reached live play.

```sh
python3 tools/smoke.py --keys build/replays/arcade-b.csv --fighter ryu --profile-fight --fight-start 2297 --rounds --frames 7300 --out build/arcade-b
```

An instrumented run counted direct 4bpp conversions for both primary layers and the extra band. There were none during the first round announcement, the sampled fight or KO. The map had one 218-tile update. Both the scroll registers and layer enables changed by scanline throughout the fight. A lost or misaligned transfer could move the HUD even when its tiles were unchanged. This observation narrows the search but does not establish a physical cause.

The shared adapter now has opt-in double buffering for scroll and display control. The two 8 KiB pages at the top of main background VRAM leave the fighter data in E, G and I untouched. Only the back page is written during preparation. DMA1 and DMA2 use the selected page until the next eligible VBlank. Each stream includes a complete extra scan and a row-zero guard. Compatible primary tile edits use the inactive character page even without a base change. More complex raster layouts use the existing path.

On the map, a 20,941-byte audio upload coincided with a 41-refresh pause at guest 1,860. The profile found 1,406 synchronization calls and 285,270 wait retries over guests 1,859–1,862. The ARM7 live poll optimization observes the first beat, then runs the same SPC opcodes together until a port write or stop could change an observation. It restores the exact 2/3-cycle boundary before deciding the result. A pending PC swap stays scalar. Tests compare 2,880 byte and word cases against full scalar state, including timers, queued input and stop instructions, for each IPL handshake mode.

| Ryu versus Dan | Previous refreshes | Buffered build refreshes |
| --- | ---: | ---: |
| World map, 1,822–1,931 | 153 | 132 |
| Longest map wait, 1,860 | 41 | 21 |
| First round setup, 1,931–2,297 | 647 | 561 |
| First live window, 2,297–3,497 | 1,201 | 1,201 |
| KO, 4,898–5,382 | 531 | 501 |
| Second round setup, 5,517–5,708 | 289 | 242 |

The active window ran at 59.78 guest FPS in the timed emulator. It included 522 RAM hits, 283 pose hits, two graphics pack reads at guest 2,298, zero live decodes, 34 ROM pages and two packed instruction loads. The non-audio gap at 1,933 still took 51 refreshes. The regular cartridge leaves an estimated 14,357-byte boot margin. Its SHA-256 is `64314dce3f71745924f438354c0df43946fdeb56d754ce58fdffb27aa51e5844`.

All 6,689 common guest entries matched sampled input, requested pad and WRAM hashes. In 5,828 changed top-screen images, three startup images at guest 0 or 1 differed. The sequences thereafter matched, including map, KO and round two. Adon versus Zangief passed the separate resident graphics test with 19 ROM page loads and 59.78 FPS. Its 1,202 changed fight images matched. The release of X was sampled one entry later at 3,501. The 45 differing WRAM hashes reconverged at 3,547.

For a hardware comparison keep the same card and caches. Record the lower screen if a health bar jumps. Lost counts missing expected scanline DMA channels at VBlank, modulo 1000. IRQ and DMA are interval counts for late VBlank starts and late uploads. Zero counts cannot rule out a misplaced line. Use `SFA_LOCAL_RASTER=0` to isolate the VRAM path and `SFA_LIVE_BURST=0` for the earlier ARM7 loop. Rebuild both processors. No game addresses, replay rules or fighter policy belong in the shared adapter.

## Shared compiler baseline and flashcart investigation

The physical DS report for the previous playable build was 43–60 FPS with a low-50s average, pauses between character select and combat, and flicker. The stock interpreter times the ARM9 cache with ARM7 audio and JIT off. Its warm NitroFS files do not reproduce DLDI latency, card IRQ masking or physical LCD scanout. Use counts to compare demands on storage and use the device to check the result.

### What moved upstream

* In snesrecomp-go the IR recognizer proves a direct byte or word read of an APU latch, a comparison with unmodified A and a Z branch. The emitter requires a two-instruction self-loop with unchanged widths and no intervening hook. BNE waits for equality and BEQ waits for change. Indexing, different banks, straddling the port range, additional effects and uncertain exits keep the scalar path. The first scalar read remains observable. Batches of up to 32 live reads stop on the qualifying sample, with scalar-equivalent phase and C/N/Z handling. Preserve tracing and watchdog fallbacks. The compiler, runtime, adapter and ARM7 must agree on the poll protocol.
* In snesrecomp-nds the compact runtime list pair automatically adds the common promoted call and return helpers, using 4,724 more ITCM bytes in this link. Custom placement lists keep their own budget. Tiled row indexing defaults on. Repeated register rows can reuse text scroll, layer enable and blank-line decisions when the renderer proves they are identical. Dense handling remains available.
* Individual audio accesses remain the default for unvalidated games. This port selects the tested shared upload-polls mode. The control keeps upload transport and switches general polls back to scalar. The game still owns the mapper, task scheduling, audio restart handshake, cache files, pose tables and fight specializations.

### Repeatable control

Run `sh tools/baseline.sh` from this project. It builds in a fresh ignored subdirectory and leaves the playable cartridge alone. Its test image contains the local ROM and caches. Keep that directory private. Use `SFA_SCALAR_POLLS=1 sh tools/baseline.sh` for the scalar control. The script uses the same two first-round replays and requires all graphics in both combat windows to come from memory.

`SFA_BASELINE=1` disables the sprite, command and frame specializations, port ITCM list, storage and video overrides, and private compiler, audio and row patches. The build still uses the game's required integration, stock 4 MiB layout, ARM7 sound, promotion budget of 9,000 guest instructions, packed IR and resident graphics. These are measurements of the shared code in this port. Other games can differ.

| Build | Ryu FPS | Adon FPS | Ryu setup refreshes | Adon setup refreshes |
| --- | ---: | ---: | ---: | ---: |
| Original shared checkouts with scalar polls | 56.26 | 55.57 | 1,150 | 1,084 |
| Updated shared code with scalar polls | 58.27 | 58.61 | 1,170 | 1,105 |
| Updated shared code with upload-polls | 58.32 | 58.56 | 794 | 721 |
| Previous playable build | 59.63 | 59.58 | 785 | 700 |
| Updated playable build | 59.78 | 59.78 | 769 | 690 |

The original controls used b30ee72e0fd0 and cf85b2ed17b5. Ryu versus Dhalsim uses guest 3,000–4,200. Adon versus Zangief uses 3,500–4,700. Setup starts when the pre-fight menus exit at Arcade state $00000402 and ends at the first $02040402. These guest ranges are 2,492–2,987 and 3,077–3,469. Measure the two phases separately. The scalar variant improved both fights but cost 20 and 21 extra setup refreshes. Enabling the validated transport recovered 376 and 384 setup refreshes relative to that variant.

### Where the storage traffic went

A full pose pair was already resident. Ryu used 506 cache and 194 pose transfers. Adon used 478 cache and 204 pose transfers. Neither 1,200-interval window used the graphics file, live S-DD1, LZ10 or packed instruction paging. The much larger remaining demand was ordinary 2 KiB ROM pages.

The port now lends 96 KiB of palette scratch to the 72 KiB permanent ROM cache while the front frame permits it. This adds 48 slots without displacing a pose. The pager invalidates every borrowed mapping and fast pointer before the renderer writes the buffer. ARM9 message staging drops from 8,192 to 4,104 words, enough for a full 4,098-word command. ARM7 still runs the audio driver. The final stock link has 324,236 bytes free against an estimated 309,327 bytes at boot. The 14,909-byte difference is a forecast.

| Replay | Fight ROM loads | Setup ROM loads | Fight p95 interval | Longest setup gap |
| --- | ---: | ---: | ---: | ---: |
| Ryu | 515 → 28 | 217 → 153 | 18.43 → 17.46 ms | 82 → 82 refreshes |
| Adon | 619 → 19 | 221 → 147 | 19.68 → 19.10 ms | 84 → 84 refreshes |

Setup still reads graphics. Successful graphics pack reads rose from 19 to 24 and 19 to 22 respectively. Large transfers can use a temporary buffer when memory permits. Keep those reads separate from ROM paging and measure the tradeoff on card. The biggest pauses at 2,986 and 3,468 have no S-DD1 transfers and remain expensive.

The extra audio watch in `tools/smoke.py --profile-fight` found 48,245 bytes of uploads on each of Ryu’s two longest intervals (2,706 and 2,986) and 43,663 bytes on each of Adon’s (3,188 and 3,468). The earlier interval took 70 refreshes in both runs. Equal byte counts alone do not establish equal payloads or redundant work. Next, time the restart handshake, reads from ROM, ARAM writes and final acknowledgement separately before changing timing or attempting reuse. The shorter stalls at 2,494 and 3,079 had zero upload bytes and need a separate profile.

### Display and regression checks

The port enables sparse tile updates and repeated tiled HBlank tables. With compatible tables, a late VBlank defers starting an upload past line 199 and defers register publication past line 258. The previous tables can run for an additional scan. This cannot undo a write already made to visible VRAM, protect against arbitrary multi-frame interrupt masking or repeat a single-source palette subtraction stream.

Against the previous playable cartridge, all 4,455 common Ryu entries and 5,504 common Adon entries matched requested inputs, sampled pad and WRAM. The 331 and 328 changed setup images matched in order. The fight sequences matched 1,202 and 1,201 changed top images using start/end offsets of −1/0 and 0/−1 respectively. In the separate original-to-shared Adon comparison the sampled X release shifted one entry at 3,501, with state reconverging by 3,547. All 1,201 original changed images still matched after aligning the display boundary.

Recheck on the same flashcart with the existing caches. The lower panel reports ROM IO as the interval percentage spent seeking and reading ordinary ROM pages. IRQ counts late interrupt starts and DMA counts late uploads. Compare those values at a visible glitch with steady play. `SFA_STORAGE_GUARD=0 sh tools/build.sh` restores the former storage, staging and video settings as a group. Use a full rebuild for comparisons.

## Resident fighter graphics and ARM9 profiling

### Three hotspots in live combat

These are cumulative timed stock-interpreter builds with ARM7 audio. Each measurement uses the same 1,200 Ryu combat intervals starting at guest 3,000. The changes through the residency experiment were measured before adding the startup display. Link layout affects the ARM9 cache, so repeat the measurement for the exact cartridge.

| Build | Display refreshes | Guest FPS | p95 interval (ms) |
| --- | ---: | ---: | ---: |
| Previous HLE | 1,344 | 53.42 | 28.83 |
| Packed decoder transitions and short lookahead | 1,330 | 53.98 | 27.24 |
| Indexed text and blank scanlines | 1,319 | 54.43 | 26.96 |
| Promoted activation and return code in ITCM | 1,265 | 56.75 | 25.18 |
| Additional hot bus, scanout and call code in ITCM | 1,235 | 58.13 | 23.94 |
| Trace-based raw disk cache | 1,201 | 59.78 | 17.59 |
| Both complete fighter tables resident | 1,205 | 59.58 | 18.38 |

Adon over guests 3,500–4,700 went from 1,457 to 1,268 to 1,205 refreshes (49.27, 56.62, 59.58 FPS) for the previous HLE, disk and full-pair builds. The raw cache had 171 unknown Adon requests during the interval. Full residency removed those reads and decodes. The small Ryu regression against the disk-only experiment buys predictable availability of moves that a trace may never exercise. Neither sample guarantees constant 60 FPS. Before the startup display the worst interval still took 33.35 ms for Ryu and 38.22 ms for Adon.

### Compiler and runtime candidates

1. **Pack finite-state transitions into a single indexed load.** [S-DD1](../chip/sdd1.c) combines the probability state and prediction bit, then loads the order and both successor IDs from one word. The reservoir looks ahead only inside the current buffer and falls back to exact reads at the end. Decode plus refill went from 112,026 to 94,670 modeled ARM9 cycles per frame before any disk caching. S-DD1 remains a port routine. In the compiler, look for bounded indices into immutable parallel tables, with one common selector and small outputs. Prove alias independence, widths and evaluation order. Do not speculate a bus read, cross a bank or turn a short final code into an extra page fault. Test final-byte exhaustion, prediction toggles and odd lengths.
2. **Reuse runs of equal state across consumers.** The [private renderer patch](../tools/video-rows.patch) reuses captured register boundaries for layer controls, brightness and early layer enables. Only the final two rows before a display change need the enable lookahead. Preserve row zero, consecutive single-line transitions and independent fourth-layer scroll. Keep dense processing for priority bands, affine and other independently varying rows. Every HBlank DMA row still exists. Video preparation fell from 93,951 to 86,288 cycles in isolation. This is principally a snesrecomp-nds improvement. For IR, a comparable transformation needs a stable invariant predicate and a proof that omitted repeated operations lack observable effects. The adapter checks exercise 6,144 text tables and compare 1,024 blank-line plans with the scalar path.
3. **Use call-edge frequencies to place code and specialize activations.** The [ITCM list](../port/itcm.txt) feeds the adapter's existing placement tool. Eight routines occupied 4,724 bytes and reduced `sr_promoted_call_open` from about 70,979 to 45,514 cycles per frame. The final placement uses 29,232 of 32,768 ITCM bytes including system code. No guest activation semantics were removed. For snesrecomp-go, distinguish a proven leaf with a balanced RTS/RTL from paths that can escape, enter a dispatcher, or transfer a return to another owner. Emit the guest stack bytes, preserve PB, S, M/X, direct page, observer and resume state, and materialize the full activation before any possible side exit. Include adjusted return addresses, mixed widths and indexed tail transfers in negative tests. For snesrecomp-nds, rank groups by measured instruction misses saved per resident byte and include interworking veneers. Benchmark placement separately from semantic optimizations.

### Graphics storage and first launch

- The regular build packages only the packed instructions in NitroFS. [The stock loader](../port/game.c) operates on the user's verified cartridge. Missing caches are created on the card. The explicit private emulator build is isolated under `build/private`. Its writable-flashcart substitute is a pair of private NitroFS files. They never go into the regular cartridge.
- [The pose writer](../chip/poses.c) walks 19 tables from the US directory at DF:B618. Each six-byte entry describes a tile count, source and destination. A zero count is skipped. Shared sources within a fighter retain the longest decoded prefix. Independent word-aligned LZ10 blocks permit DS BIOS expansion. Raw blocks win ties. The tables total 3,904,768 uncompressed payload bytes. The card file occupies 3,074,048 bytes including indexes, headers and sector rounding, 21.3% smaller.
- The raw [secondary cache](../chip/pack.c) uses 1,230,336 bytes for 577 observed offset/length pairs at 531 physical offsets. It can include duplicated fighter data for scenes outside combat. Generate its metadata with `python3 tools/assets.py build/verification/reference/*`. Checksums cover the exact output length before any DMA is issued. Oversized, missing or failed entries use live S-DD1. The 24 KiB RAM cache remains first in the lookup order.
- Both files have completion markers. Only an interrupted file marked by this writer can be restarted in place. Unrecognized existing files are preserved. Read errors disable the affected cache and retain the scalar path. The loading display borrows the first 96 KiB of background bank A before gameplay, then clears it. The top bar follows ROM verification, general graphics and pose generation. The lower screen displays a first-launch notice.
- In round setup ($C8–CB = $00040402) read fighter IDs at $07A2 and $0A22. Load the pair once, validate complete tables before publishing them, and skip the second load for a mirror match. The largest two compressed tables total 440,320 bytes. Pairs that fit fully decoded expand backwards during setup. Larger pairs keep independent LZ10 blocks resident and expand only on RAM misses. No storage lookup is necessary for a valid resident pose. Stage setup, unrecognized transfers, ordinary ROM reads and instruction paging still have separate costs.
- Reserve 256 KiB from the second ROM cache and 120 KiB from the first, leaving 36 ordinary 2 KiB pages. The remaining 80 KiB come from E above its single 16 KiB OBJ table and LCDC banks G and I. Only word accesses are used in these VRAM regions. A/B hold backgrounds, F holds palettes, H holds the sub console and C/D retain 256 KiB for ARM7 audio. Changing OBJ table count, touch menu, split-screen or 3D ownership requires revisiting this layout. The 456 KiB total holds every tested pair. Peak occupancy was 464,896 bytes.
- Setup took 19 and 21 refreshes at the initial pair load in the Ryu and Adon runs. A private ARM9 cold-start harness compared the writer's output against reference bytes using the emulator's read-only filesystem. Both files completed with zero mismatches by display 2,697 (about 45 s). This omits DLDI writes and physical flashcart timing. Measure both cold and warm boots on hardware, including incomplete writes, free space, audio and heap high-water marks.

### Regression evidence

Host tests compare 121,524 pose requests across all 361 ordered pairs against direct S-DD1. A separate local comparison checked 2,993 distinct per-table offset/length entries against Snes9x. An ARM9 harness exercised the two largest tables and another expanded pair, matching 657 stored records against live S-DD1, including 374 LZ10 calls on the large pair. All 7,539 reference transfers matched with direct decoding, RAM caching and disk caching. Prior to adding the startup screen, the rematch and attract-mode checks matched all 12,993 and 18,050 shared WRAM entries respectively. Startup work can change which VBlank samples the X button. Retain the original inputs when reporting timing.

Use `--profile-fight --check-resident` to require both pose hits and zero disk or S-DD1 use within the combat interval. It separately reports ordinary ROM and instruction page loads. `tools/compare_replays.py` remains strict by default. With an independently established VBlank offset, `--display-phase 1` compares the entire ordered candidate image sequence one changed image later. It cannot skip a mismatching input or WRAM hash.


### Final loading-screen build

The 4 MiB test image with the final loading screen measured 59.63 FPS for Ryu (1,204 refreshes, p95 18.43 ms) and 59.58 FPS for Adon (1,205 refreshes, p95 19.68 ms). Ryu used 506 RAM hits and 194 resident pose reads. Adon used 478 and 204. Both were fully expanded before combat. No live decodes, disk graphics hits or packed instruction loads occurred during those windows. Ordinary ROM paging still made 515 and 619 loads of 2 KiB respectively. Instrument page identities and reuse distance next. Test a variable split with the pose store before changing the shared replacement policy.

The changed top-screen sequences each matched 1,201 images at offset +1. Ryu matched all 4,254 shared inputs and RAM hashes. Adon sampled Right instead of Right+X at 3,501 compared with the previous HLE build. The WRAM hashes diverged for 3,502–3,546 only. Compare the same input against the pre-HLE Adon run to check the equal-sampled-pad case. Results and first-launch captures live under `build/resident/boot` and `build/resident/setup`. The normal cartridge was identical before and after the private test packaging step. Its NitroFS inventory has one 147,456-byte IR file.

The host generation tool can refresh the pose table validation constants with `cc -O2 -DSFA_PRINT_TABLES -Iport tests/pack.c chip/poses.c chip/sdd1.c -o build/pose-index` and `build/pose-index sfa2.sfc -`. Compare its output with `chip/pose_index.inc` before changing a ROM mapping or codec. No extracted graphics belong in the shared projects.

## Live combat optimization pass

The measurement uses a stock 4 MiB interpreter, timed ARM9 cache, live ARM7 sound and guest-indexed controller input. The first sample covers guest entries 3,000 through 4,200 of Ryu versus Dhalsim. All 1,200 intervals are live combat. Wall-clock emulator throughput and the diagnostic screen's instantaneous FPS are unsuitable for comparing these builds.

| Cumulative experiment | Display refreshes | Guest FPS | Median ms | p95 ms |
| --- | ---: | ---: | ---: | ---: |
| Previous audio build | 1,534 | 46.80 | 19.42 | 33.77 |
| Batch sprite lists | 1,460 | 49.17 | 18.22 | 32.63 |
| Streamline S-DD1 | 1,444 | 49.72 | 18.26 | 31.24 |
| Reject mismatched commands early | 1,362 | 52.71 | 17.07 | 29.24 |
| Skip empty projectile scans and repeated controller reads | 1,345 | 53.38 | 16.84 | 28.93 |
| Also try renderer span, row and sparse affine options | 1,345 | 53.38 | 16.84 | 28.81 |
| Final build with original renderer | 1,344 | 53.42 | 16.85 | 28.83 |

Ryu gained 14.1% in guest FPS and took 12.4% less display time. The slowest interval fell from 63.0 to 54.32 ms. Both runs made 700 S-DD1 transfers with 506 cache hits. All 1,201 changed top-screen images matched in order. Longer replays matched on sampled pad and WRAM hashes for all 16,075 shared entries through a rematch and 17,679 in attract mode. They saved 1,491 and 574 display refreshes respectively.

Adon (`grid01.csv`, guest 3,500–4,700) improved from 1,599 refreshes to 1,457, or 44.90 to 49.27 FPS. Both runs made 682 transfers with 478 hits. All 1,201 changed images matched. The requested DS keys matched across 5,896 entries, but at guest 3,501 the optimized run still sampled X held with Right (R0 = 640). The baseline sampled Right alone (128). The next entry agreed again. The first WRAM difference included the corresponding controller bit at $AA. WRAM hashes differed for 3,502–3,546 and then reconverged. The comparison tool now checks the sampled pad at RtlRunFrame entry before comparing WRAM.

In a separate control, move only the X release from 3,501 to 3,500 in a copy of the input file for both builds. The sampled pad and WRAM matched across all 5,896 shared entries, and the 1,201 changed images matched in order. The original replay and timings above remain unchanged.

The extra renderer options cost 3,400 bytes in the link budget. They are off. Time outside the guest frame stayed around 5.1 ms. Relinking can shift ARM9 cache conflicts, so measure complete builds and revisit small deltas on hardware.

### HLE behavior and candidate IR transformations

1. **Combine repeated reads from an immutable record stream.** [Sprite assembly](../port/sprites.c) handles the promoted loops at C0:5C93 and C0:5B6D. A four-byte stride feeds signed offsets, tile selection, flip bits and the packed high OAM table. The original inner calls ran about 37 and 5 times per fight frame. One bounded ROM copy per list avoids repeated mapper lookups. Preserve the actual overlapping word stores even for rejected sprites, two-bit carry packing, direct-page temporaries, stack residue and final flags. Decline bank crossings, oversize lists, aliasing layouts and possible non-local exits on the final high-table byte. The compiler candidate is a guarded read-only affine span feeding a loop with a leaf call. Prove the source stays in immutable storage, preserve address wrapping and a scalar fallback, and compare full memory after clipped and full lists. Keep the OAM addresses and formats in this project.

2. **Specialize a constant tail target through a dispatch and an early return.** Eight C6 sites point at the same command checker. [The local fast path](../port/commands.c) handles a fresh slot with a mismatched first direction, ending at C6:106C. Partial commands and potential matches go through the original code. The common path reduces full dispatcher entries from about 10.14 to 0.07 per frame. For the compiler, propagate a known table pointer through the direct-page store, guard the dynamic selector, and inline only the proven leaf ending with the expected stack depth. Side exits must rejoin before any irreversible writes. Preserve scratch values and CMP carry across the zero return. Compare costs against both generic promoted calls and the full registry lookup.

3. **Summarize loops over inactive objects.** [The projectile scans](../port/frame.c) have constant strides and no observable calls when all tested flags are clear. C0:B12A visits 15 outer slots and C0:AE7A visits 16. Detect induction variables and a single predicate controlling the expensive branch. A read-only prepass is safe only for stable RAM with disjoint writes. Preserve final loop indices, flags and last-iteration stores. Include the last active element, which differs between these loops, in the synthetic fixture.

4. **Carry status-poll recognition through promotion.** The promoted C0:020C loop reads $BF:4212, shifts bit zero to carry and branches on busy. Its NMI owns input sampling. This reduced promoted byte reads from about 69 to 11 per NMI. Reuse the runtime's existing same-status skip only on the taken edge and charge the hardware-read estimate for skipped accesses. Keep real reads across HBlank, line and auto-joy transitions. A generic lowering must require a compatible checkpoint owner, the right register bank and width, no intervening effects and no observable reads. The existing generic helper declines installed checkpoint owners. Do not relax that guard globally. Test identical beam position, elapsed cycles and input edges.

Start upstream with the constant dispatch target and early exit. It saved 82 refreshes in this sample, followed by 74 for sprite assembly. The final profile still charges about 71,134 ARM9 cycles per frame to `sr_promoted_call_open` and 42,916 to `sr_compact_run`. Measure activation and dispatch separately before changing calling conventions. For snesrecomp-nds, investigate the roughly 93,951 cycles per frame in `SnesDs_VideoHwPrepare` with image comparisons enabled.

### Work that belongs in the port

[The S-DD1 decoder](../chip/sdd1.c) consumes Golomb suffixes with a small reversal table, stores the final-symbol bit in the run counter and uses the low byte of the bitplane history as output. Include the out-of-line refill function when comparing costs. The original decoder cost about 129,086 modeled ARM9 cycles per frame. The revised decoder and refill cost about 112,025 combined. Use the host vectors and private captures to check every byte, including truncated inputs and cache failures. The 24 KiB decoded cache and external-ROM format are unchanged. A simple LRU simulation over the four traces showed variable gains and did not include the cost of packing a variable-size arena.

### Reproduction

Build with `EMBED_ROM=1 sh tools/build.sh`. Each of `SFA_SCALAR_SPRITES=1`, `SFA_SCALAR_COMMANDS=1` and `SFA_SCALAR_FRAME=1` disables one group of generated bindings on full regeneration. The decoder is independent. The site checks in [sprites.py](../tools/sprites.py), [commands.py](../tools/commands.py) and [frame.py](../tools/frame.py) should fail if the expected generated layout changes. They remain port-local experiments.

```sh
python3 tools/smoke.py --profile-fight --fighter ryu --frames 5350 --out build/profile-ryu
python3 tests/replays.py
python3 tools/smoke.py --profile-fight --fighter adon --keys build/replays/grid01.csv --fight-start 3500 --frames 6900 --out build/profile-adon
python3 ../melonDS-bigram/tools/bigram_runner/execution_report.py build/profile-ryu/profile build/profile-ryu/guest.csv --symbols build/profile-ryu/symbols.txt
python3 tools/compare_replays.py --fight-screen OLD/guest.csv NEW/guest.csv
```

Use a fresh output directory per run. For Adon pass `--fight-start 3500` to both tools. The earlier start includes the stage transition. Compare the ordered hashes of changed top-screen images independently of the number of repeated refreshes. The lower screen contains timing diagnostics and will differ.

## Priorities for snesrecomp-go

### 1. Keep task resumes reachable with the right CPU widths

A frame counter kept moving after a knockout even when Arcade stopped advancing. Two scoring continuations, `DA:DAFC` and `DA:DB01`, needed M0 X1. On Continue the routine at `C0:15C0` called a fade at `C0:067D`. Code existed for the block at `C0:15F4` inside another function, but a later scheduler RTS at `C0:0144` could not dispatch to it independently. The fast replay reported a dispatch miss at frame 8894. Adding the M1 X1 entry restored character select and a live rematch.

* See [pinned continuations](../port/continuations.h), [the scheduler adaptation](../tools/tasks.py), [game task switches](../port/game.c) and [registry assertions](../tests/registry.py).
* The current workaround relies on `--host-source` and checks generated C by spelling. Evaluate an explicit set of required PC, M, X triples in the existing reachability pass. Report how each one was kept, aliased or discarded after width pruning. Fail generation when a required live dispatch slot is absent. Distinguish a block label from a callable entry.
* Exercise a synthetic caller that yields, changes S with TCS and resumes through PLP, PLY, PLX and RTS. Vary index width and enter at both the restore routine and its middle. Check PC, S, D, flags, register truncation and return scope across the switch with promotion on and off. Keep paired host returns only when the live guest stack still proves the pairing. Retain normal direct calls on the fast path.
* Keep scheduler PCs, task stack ranges, polling addresses and the specific register saves local. Replace the generated-C rewrite only after a general lowering passes this fixture and a cross-port comparison.

### 2. Audit nested tables before generating more native code

The local [compiler patch](../tools/mapper.patch) suppresses automatic indexed-table recovery for this mapper. Thus a missed branch here does **not** establish that the stock inference algorithm would miss it. Remove this coupling in a controlled test. Compare inferred bounds and live targets against explicit declarations, including invalid targets and code size. Start with the existing `indirect_dispatch`, `rts_dispatch` and `rts-webs --suggest` facilities.

| Local evidence | General test to add |
| --- | --- |
| Stage setup at `C0:B7C7` and rendering at `C0:B916` use different widths | Two tables with the same index domain and different destinations and M/X states. Check both after pruning. |
| Adon, Birdie, M. Bison and Dan all reached `C5:6B73` against Rolento. A longer run reached `C5:6C07`. | Follow a nested state byte through `JMP (abs,X)`. Include a non-adjacent table, repeated addresses, and two nested tables. Check the second level independently. |
| A demo called `C5:CA1A` through `JSR ($C1DB,X)` at `C5:C143`. The table contains zero slots. The callee indexes data in BF and uses DEY, PHY, RTS. | Allow sparse tables with proven holes. Distinguish the data bank supplying a word from the program bank where RTS executes. Check the adjustment for the pushed return value exactly once. |
| The same PC may be present only at a different width | Export machine-readable dispatch slots and reason codes. Compare required entries after the final prune, including width aliases. Keep trap paths for unproven inputs. |

For an index with no proven bound, emit a candidate list and the evidence available to the user. Avoid decoding adjacent data as code. Measure code growth, register coverage, stack use and timed replay performance together. The current build has 4,146 configured entries and 4,832 variants across 11 banks. The 574 indirect trap sites and 479 stub markers are static counts. Some sites resolve through the live registry.

### 3. Separate board support from decoder and DMA policy

The [reset-map fixture](../tests/sdd1_test.go) checks a 4 MiB board with no SRAM. Examples include `00:FF90 → 007F90`, `BF:B16B → 1FB16B` and `C0:8000 → 008000`. The current port rejects changes to the reset mapping. The override in [runtime.patch](../tools/runtime.patch) assumes a single board and must stay private in this form.

* Add chip-qualified mapping in the Go image reader and C runtime together. Run the same vectors through opcode fetch, data read, ROM paging, fast DMA and ordinary reads. Retest LoROM, HiROM and Super FX. Treat dynamic windows and SRAM variants as separate work requiring fixtures.
* Compare cached and uncached decoded bytes and post-DMA register state, including channel enable masks, zero-length encoding, boundary crossings, partial reads and multiple active channels. The local [board](../port/board.c) only handles the observed fixed-source VRAM and WRAM modes. Keep unsupported cases observable.
* Four local reference captures exercised 7,539 transfers totaling 11,531,830 bytes. Both decoding paths matched the reference data. The 24 KiB cache served 5,376 transfers. These are counts across independent captures, not the hit rate of a single Arcade match.

### 4. Respect HDMA changes made by raster IRQs

The original private implementation is now [the legacy fallback](../tools/legacy-hdma.patch). The first IRQ arms HDMA, a middle IRQ changes brightness and timing, and the last disables it. The shared interface and synthetic regression checks above cover this schedule. The visible crop and raster schedule stay in this port.

## Priorities for snesrecomp-nds

### 1. Make the first failure actionable on a stock DS

A missing dispatch can otherwise return into a partially completed guest operation. The local strict mode redirects runtime warnings into a full-screen halt on the diagnostic LCD. See [the failure panel](../port/game.c). A reusable option would route an event from the C runtime to the DS diagnostic backend. Capture the first failing frame, source, computed target when known, opcode or transfer kind, index, S, DB and M/X. Distinguish an unknown target from an actual zero. Preserve the report across the abort footer. Test a bad index, missing width, missing callee, and a valid dynamic dispatch with strict mode on and off. Keep the public build's behavior opt-in.

### 2. Budget packed instructions, ROM reads and decoded blocks separately

The stock link reports 318,228 bytes free before boot allocations against a 309,327-byte estimate. The 8,901-byte difference is forecast headroom. It does not measure worst-case stack or heap use. The packed file contains 20,664 records in 144 KiB, with no preloaded prefix. The promotion budget is 9,000 with a game-specific hot list. See [packed record binding](../port/packed_ir.c), [cache](../chip/cache.c) and [build configuration](../tools/regen.sh).

* Instrument `arm9/packed_records.c`, ROM paging and the port's decoded-block cache independently. Count loads, hits, bytes and wait ticks by scene. Include peak heap, stack guards and each linked section. Use the existing DS timing probes and the same display-frame boundaries as the input run.
* Compare one change per run. Try promotion thresholds, cold record grouping and replacement policy separately. Compare sustained guest FPS, transition stalls, cache misses and p95 frame cost on the same fight. An older smaller build measured 44.8 FPS without decoded caching and 55.1 with it. This comparison only applies to that older pair. Repeat the A/B after expanding coverage.
* Keep DS BIOS LZ77 as a future experiment. Compare total storage including index, padding, repeats and fallback, exact decoded bytes, peak RAM, cold flashcart reads and whole-frame timings. Only adopt if size is comparable and speed improves. Keep asset identification and conversion rules local.

### 3. Preserve real ARM7 audio while measuring uploads

The [local upload helper](../port/upload.c) starts a genuine IPL block and waits for an acknowledgement before copying its tail to audio RAM. Use `SFA_PACKET_REFERENCE=1` as a comparison. Compare command timing, final ARAM bytes, token wrapping, bank-end splits, transition stalls and audible playback on hardware. A reusable primitive should expose bounds and completion guarantees. Keep the C7 routines, token rules and knowledge of when this SPC driver waits in the port.

### 4. Check game progress independently of emulator throughput

The [smoke test](../tools/smoke.py) uses the timed ARM9 cache with 4 MiB and no JIT. The faster roster sweep is a separate diagnostic run. Opponents and frame boundaries can differ. The runner should support optional declarative milestones and a final progress window. Keep the actual WRAM addresses and expected states in game-owned test data.

The Arcade replay samples `$C8–CB` and checks live combat, KO, scoring, round setup, more combat, another KO, results, Continue, acceptance and another playable fight. The player ID at `$07A2` verifies character selection. A frame counter alone missed an animated stall. A single end sample can also land in a long KO transition. Keep the original stall threshold and extend the replay far enough to observe the next state. Save both native screens, the last state, and the frame of the last guest advance upon failure.

## Next comparison

1. Run the synthetic mapper, scheduler, nested-table and HDMA tests without a game ROM.
2. Compare the shared implementation to the local patch on the same US dump and key CSV, with the same promotion settings. Check state at matching guest boundaries and visual output at matching scene milestones.
3. Confirm no regressions on another port, then measure the normal external-ROM build on a 4 MiB flashcart with audio enabled. Record any differences before removing a local workaround.

Keep game data, private cartridges and local traces out of shared repositories. For each new issue, record the failing input and state, local fix, proposed shared test, remaining uncertainty and evidence from the next run.

## Reproducing the local evidence

* The build-local trace bundle is ignored by Git. Run `sh tools/test.sh build/verification/reference/{demo,full,ryu,match}` in zsh or bash. The generated C and host compiler must already exist. Only the private captures contain ROM-derived data.
* Use `python3 tools/smoke.py --rematch --fighter ryu --out build/recheck` and then `python3 tools/hitches.py build/recheck/guest.csv`. The latter reports the display-frame gap, task before and after, transfers, cache hits and modeled misses. It expects the timed test's watch order. It cannot attribute all elapsed time to a given subsystem or capture a final hang with no subsequent boundary.
* The diagnostic roster sweep uses the fast runner adaptation in `build/verification/fast.patch`. It observes the game counter on display boundaries and can miss intermediate guest steps. This validates inputs and progression. Use the interpreter for frame timing. The separate `capture.patch` only adds periodic native paired screenshots. Neither patch changes the sibling checkout.
* The pre-title-fix run in `build/verified` measured 102 display refreshes between guest entries 12104 and 12105 during a knockout. It subsequently reached live play again at 12547. The gap from 9910 to 9911 during the rematch setup was 251 refreshes with zero completed S-DD1 transfers. The gap into live combat at 10191 was 199 refreshes with zero completed transfers. These observations justify profiling upload waits, packed-code fetches and ROM paging separately before prioritizing a new compression format. They do not identify the cause.
* Leaving the title unattended exposed the missing `D2:C671` case at `D2:C643`. Input-driven fights skipped this four-way dispatch. The local regression checks all four entries at `D2:C646` and exercises the idle sequence separately. Include idle, menu and results paths in future reachability profiles.

## ARM7 synchronization investigation

### A lost request during an SPC restart

Unattended playback stalled at guest counter 12,152 in the fast runner and in the 4 MiB timed interpreter. ARM9 was waiting at C7:01B3 for the SPC's $BBAA ready word. Between DS refreshes 16,398 and 20,000 in the timed baseline, synchronous reads advanced from 308,903 to 947,164. The ring consumer advanced by 1,276,542 words, the SPC clock advanced and uploaded bytes stayed at 437,104. The two processors were still communicating.

In the separate latch capture the driver had just processed $70 when the $FF request arrived. The SPC was at $0417 in the startup sequence. The driver cleared its inputs through $F1 before responding, then continued ticking on $2143 with both reply bytes zero. A stack sample in Sync alone had hidden this sequence.

[The port's handshake](../port/protocol.h) covers C7:01A5 and C7:01C1. It waits for the real ready word. After 32,768 reads it samples the heartbeat and allows 16,384 more reads. Only if the heartbeat changed and the reply is zero does it reissue the initial command once. It allows 65,536 more reads for the ready word and reports a timeout on failure. No payload is retransmitted. The thresholds are conservative limits in emulated reads, independent of the size of a remote batch. The commands, retry policy, heartbeat and upload destinations belong to this game. Other drivers may treat a repeated command as a second sound effect.

### Reusable changes to evaluate upstream

* **snesrecomp-go** can recognize a two-instruction CMP long and BEQ or BNE loop where the branch targets that CMP. The [emitter experiment](../tools/audio-compiler.patch) found 11 generated call sites in bank C7. Only byte or word accesses wholly within $2140–43 in a hardware bank qualify. The first comparison is scalar. At a taken branch, [the runtime](../tools/audio-runtime.patch) verifies accumulator width and instrumentation constraints, accounts for the actual read count and updates carry, negative and zero from the returned value. With no applicable callback it takes the original loop. Retain the existing X-register optimization separately.
* **snesrecomp-go runtime** can reuse the IPL packet timing representation for both kinds of comparison. Keep the first binary64 addition. Subsequent additions of 16/7 cycles occur on a grid with 51 fractional bits. A 32-bit bitmap describes which polls need three cycles instead of two. Use the actual stopping index to account for the elapsed cycles and remaining fraction. This removes the 32-entry arrays of doubles and cycle counts. [The phase test](../tests/phase.c) checks every prefix against scalar arithmetic at rounding boundaries and 100,000 pseudorandom phases. Revisit the grid if the port access cost changes.
* **snesrecomp-nds** can support both stop conditions in one bounded ring operation. The [adapter experiment](../tools/audio-nds.patch) adds a stop-on-change bit at position 19. The normal equality encoding is unchanged. ARM7 observes each read and stops at the first qualifying value or 32 reads. ARM9 and ARM7 must be built together. The local build combines polling with the existing upload configuration. A shared option for this combination would remove the duplicated flags. Preserve the scalar fallback for tracing and other backends.
* **Cross-port checks** should start with existing X-register waits. The local generated trees contained four such call sites in SMKDS and three in PilotWingsDS. These counts say nothing about activation or hotness. Check active callbacks, poll counts, stopping values, delays, memory cost and sound on each port independently. No changes were made to either port or either shared checkout.

The host suite exercises byte and word changes on the actual ring with a mixed cycle schedule, immediate success, a 32-read miss and an equivalent equality stop. It runs six live-port configurations and both IPL handshake modes. The separate synthetic driver test covers lost, delayed, stale and absent replies with scalar and batched reads. Use `SFA_SCALAR_POLLS=1` to isolate remote polling while retaining the recovery code. `SFA_PACKET_REFERENCE=1` changes the bulk transfer implementation independently.

### Measurements

The timed interpreter used 4 MiB of main RAM, modeled ARM9 cache timing, no JIT and the same guest-indexed input. The table gives DS refreshes between adjacent guest entries. The middle column uses the new polling mechanism with the original floating-point scheduling loop.

| Guest interval | Previous build | Batched | Batched with integer timing |
| --- | ---: | ---: | ---: |
| 367–368, startup | 362 | 185 | 177 |
| 368–369, startup | 86 | 26 | 23 |
| 2,706–2,707, round setup | 199 | 78 | 71 |
| 2,986–2,987, first fight | 252 | 92 | 82 |
| 5,331–5,332, round two | 215 | 82 | 74 |
| 10,190–10,191, rematch | 200 | 77 | 70 |

On the first fight transition 36,839 reads were handled by 1,367 remote polls. The upload still moved 48,245 bytes. Some remaining gaps require independent investigation. The interval after guest 1,273 still took 70 refreshes with no remote polls or upload bytes, and the interval after 2,494 took 55. Profile those boundaries for task switching, rendering and storage costs before changing the audio protocol further.

The timed Arcade run matched inputs and all 13,685 WRAM hashes from guest 0 through 13,684, including the KO, Continue and rematch. It reached the last common entry on display 17,999 instead of 20,898. This saves 2,899 refreshes (48.46 seconds at 59.826 Hz) over the same sequence. There were 633,848 batched reads in 22,198 requests and no retries through that entry. The first live sample, guest 3,000–4,200, measured 46.80 FPS, previously 46.50. The useful gain is concentrated in transitions.

The unattended trace matched all 12,153 WRAM hashes through the previous stopping point. The next guest entry arrived 151 refreshes later, with one retry and another 40,953 uploaded bytes. The longer, separate fast replay reached guest 30,379 over 38,800 refreshes with four recovered starts. A 19,000-refresh fast audio capture showed a silent interval during the restart, then a varying signal on both channels around display 15,600. Peak absolute amplitude across the capture was 4,409 in signed 16-bit samples. The per-window measurements in `output/levels.csv` use approximate refresh numbers based on the total sample count.

The local trace directories `real` and `spcidle` hold the baseline timed and SPC latch samples. The `batchfight` run used the original floating-point schedule. `finalfight`, `finalidle` and `finalfast` include the new timing and per-refresh counters in `audio.csv`. The short `scalarearly` control used `tests/arcade.csv` with batching disabled. It matched all 4,737 common guest entries, and the first live transition took 243 refreshes there. The `*-check` directories use the stock runner without diagnostic changes. These are private build artifacts.

A clean build reproduced both cartridges byte for byte. The external-ROM SHA-256 is `5a5dd6d32dc770d00a4fc1b0912b3e3e984f843b4fc51b0cc0600ebc9f01e3de`. The private test cartridge SHA-256 is `b2f86051816667847efe39073ba658013a1a6b09deaf160350c751b895a8fefc`.

The local evidence is under `build/audio/`. Use `python3 tools/smoke.py --idle-regression --out build/audio/idle-check` and `python3 tools/smoke.py --rematch --fighter ryu --out build/audio/rematch-check`. Compare two saved timed traces with `python3 tools/compare_replays.py build/title-verified/guest.csv build/audio/rematch-check/guest.csv`. This checks input and the 128 KiB WRAM hashes over their common prefix. It cannot establish DSP output equivalence. The external-ROM build still needs a listening and load-time check on a flashcart.

## Earlier title and roster baseline


The earlier roster run used the private cartridge with SHA-256 `426bfe4fb6f655f2cad762db6956151eb23afb2dd3046a9023b3b9f7887f191a`. All 18 player IDs entered live combat with 45,304 active samples in aggregate. The shortest had 1,242 samples. See `build/verification/title/roster.csv` for individual input hashes, counts and last boundaries. This is a short combat check for each fighter. Full character campaigns, individual specials and endings still need dedicated tests.

The pre-audio timed run in `build/title-verified` completed 13,684 guest frames over 20,900 DS refreshes. Ryu reached the second live round at 5,332, accepted Continue at 8,401, re-entered live combat at 10,191 and reached the following round at 12,547. The run recorded 6,106 active fight frames, 5,160 S-DD1 transfers and 3,773 cache hits. See `build/verification/title/hitches.csv` for gaps of 30 refreshes or longer. The external build SHA-256 is `617c9c294fc1e5ce2c82a1b386440baf84d30c7a4d9a006ae6bdde114d340d19`.
