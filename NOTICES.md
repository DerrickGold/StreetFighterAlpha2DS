# Credits and license scope

Copyright © 2026 Derrick Gold. The [MIT license](LICENSE) applies to the
original port code, build tools, tests and documentation. It excludes the
game ROM, translated game code, extracted data, artwork, audio, trademarks
and screenshots. Third-party components retain their own terms.

Street Fighter Alpha 2 and its game material belong to Capcom and their
respective rights holders. This independent homebrew project is unaffiliated
with Capcom and Nintendo. The player contains translated game logic and
requires your own copy of the SNES game on every launch. Keep ROM dumps,
generated graphics caches and private test cartridges local.

## Components

- [snesrecomp-go](https://github.com/DerrickGold/snesrecomp-go) and
  [snesrecomp-nds](https://github.com/DerrickGold/snesrecomp-nds) provide
  the compiler, portable runtime and DS adapter. Original work in both is
  copyright © 2026 Derrick Gold. See the [runtime](licenses/snesrecomp-go.txt)
  and [adapter](licenses/snesrecomp-nds.txt) licenses.
- The S-DSP audio implementation and tables include work by Eric Tomasso,
  copyright © 2026, from [Snaggletooth](https://github.com/etroimcasso/Snaggletooth).
  See its [MIT license](licenses/Snaggletooth.txt).
- The cartridge decoder follows [Andreas Naive’s S-DD1 description and state table](https://wiki.superfamicom.org/s-dd1).
- [BlocksDS](https://blocksds.skylyrac.net/) supplies [libnds](licenses/libnds.txt)
  and [FatFs](licenses/FatFs.txt). The DS platform adapts linker files
  from the SDK. See the [SDK notice](licenses/BlocksDS-zlib.txt) and
  [MPL 2.0](licenses/MPL-2.0.txt).
- The Wonderful ARM toolchain supplies the C library. See the
  [Picolibc notices](licenses/COPYING.picolibc).
- Both screens were captured in melonDS. The emulator is distributed separately.
