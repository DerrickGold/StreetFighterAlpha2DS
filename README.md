# Street Fighter Alpha 2 DS

**v0.1.0 is a rough, single-player Arcade demo** for the original Nintendo DS
and DS Lite. You can select a fighter and play through rounds against the
CPU. Expect loading pauses, occasional graphical glitches and possible
halts. A complete Arcade run is still unverified. **Avoid Versus Mode**
because there is no second controller.

> **First launch takes about a minute.** The DS verifies your own US SNES
> ROM, extracts stage graphics and prepares fighter animations on the SD
> card. Leave **at least 5 MiB free** after copying the game. Keep the
> power on through **Stage Graphics (1/2)** and **Fighter Poses (2/2)**.
> The progress bar starts over for the second step. Later launches reuse
> both files and still require your ROM.

[Release notes](RELEASE.md) · [Setup and recovery](#first-launch-and-recovery) · [Credits and license](NOTICES.md)

| Round one | Ryu vs. Dan | Knockout |
|:---:|:---:|:---:|
| ![Ryu and Dan face off as Fight appears above the diagnostics](docs/screenshots/fight.png) | ![Dan kicks at Ryu’s guard with the performance panel below](docs/screenshots/action.png) | ![The KO banner above both fighters and the lower screen](docs/screenshots/knockout.png) |

## Play on a DS

1. Extract **`StreetFighterAlpha2DS-v0.1.0.zip`**. Copy **`StreetFighterAlpha2DS.nds`** to a writable DLDI-compatible flashcart.
2. Put your own **headerless US SNES dump** beside it as **`sfa2.sfc`**. If your launcher does not pass the game folder, put the ROM at the card root. The download excludes the ROM and extracted graphics.
3. Launch the player and wait for setup. Press **Start** at the title, choose **Arcade Mode** with **B**, then use the **D-pad** and **B** to select a fighter and confirm the options.
4. Use the **D-pad** to move and **A/B/X/Y/L/R** to attack. Press **Start** to pause. The bottom screen displays performance and error information.

<details>
<summary>Check the ROM if verification fails</summary>

The file must be exactly **4,194,304 bytes**. Its SHA-256 is
`910a29f834199c63c22beddc749baba746da9922196a553255deade59f4fc127`.
Run `shasum -a 256 sfa2.sfc` on macOS or `sha256sum sfa2.sfc` on Linux.
If you have copies in both locations, the file beside the player takes priority.

</details>

## First launch and recovery

| First launch | Arcade Mode | Character select |
|:---:|:---:|:---:|
| ![Fighter pose extraction at 69 percent with a first-launch notice below](docs/screenshots/setup.png) | ![Arcade Mode selected on the title screen](docs/screenshots/title.png) | ![Adon selected in the character grid](docs/screenshots/select.png) |

The original cartridge uses S-DD1 compression. Preparing graphics once
reduces the decoding work during fights. Both caches go in the **root of
the card**, even when the player is in a subfolder.

| Generated file | Size | Purpose |
| --- | ---: | --- |
| `sfa2v1.bin` | 1,230,336 bytes | Decoded stage and other frequently used graphics |
| `sfapos1.bin` | 3,074,048 bytes | Fighter animation tables, compressed with LZ10 where it saves space |

Only the two active fighters’ tables need to stay in memory for a match.
Your ROM remains in use. Keep the two generated files on your own card.

- **Setup was interrupted** — Restart with enough free space. The writer recognizes its own unfinished files and retries them.
- **Setup repeats or fights slow down** — Check that the card is writable. If a cache cannot be used, the demo can fall back to decoding during play.
- **A cache is damaged** — Power off and remove only the affected generated file above. Keep `sfa2.sfc`. The player recreates the missing cache at launch.

## What to expect

| Round two | Adon vs. Rolento | Two-hit combo |
|:---:|:---:|:---:|
| ![Round two begins after Ryu’s knockout](docs/screenshots/round-two.png) | ![Adon and Rolento face off](docs/screenshots/adon.png) | ![Adon lands a two-hit combo against Rolento](docs/screenshots/impact.png) |

Each screenshot shows both 256 × 192 screens captured in melonDS from the
external-ROM demo. The port targets 60 FPS on 4 MiB hardware with ARM7
audio. Flashcart speed affects loading and frame pacing. The map, round
introductions, HUD and KO sequence are useful places to watch for flicker.
The top of the Options title can appear clipped.

If the game stops, photograph **both screens**. Include the matchup,
stage, last move, DS model and flashcart or emulator. The frame number,
source and target addresses on the lower screen help identify missing
code. Please leave ROMs and generated caches out of reports.

## Source and credits

This is a static recompilation of the SNES game. See `BUILDING.md` in the
source repository for build and test instructions, and
`docs/UPSTREAM-NOTES.md` for the compiler and hardware experiments.

The [MIT license](LICENSE) covers the original port code and documentation.
Game material and screenshots are excluded. See [notices and credits](NOTICES.md).
