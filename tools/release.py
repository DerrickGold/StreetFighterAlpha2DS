"""Package only the stock external-ROM demo, player docs and notices."""
import hashlib
import json
from pathlib import Path
import re
import struct
import zipfile

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build"
NAME = "StreetFighterAlpha2DS"
VERSION = "v0.1.0"
PLAYER = NAME + ".nds"
ARCHIVE = f"{NAME}-{VERSION}.zip"
SCREENSHOTS = ("setup", "title", "select", "fight", "action", "knockout", "round-two", "adon", "impact")
LICENSES = ("snesrecomp-go.txt", "snesrecomp-nds.txt", "Snaggletooth.txt",
            "BlocksDS-zlib.txt", "MPL-2.0.txt", "libnds.txt", "FatFs.txt", "COPYING.picolibc")


def check_player(data, build):
    # A private emulator image also has a valid DS header and banner.
    # Require a single flat NitroFS entry matching the current generation.
    fnt, names, fat, size = struct.unpack_from("<4I", data, 0x40)
    header = (build / "gen/compact_v2.h").read_text()
    match = re.search(r'^#define SNESDS_PACKED_IR_FILE "nitro:/(ir-[a-f0-9]+\.bin)"$',
                      header, re.MULTILINE)
    if not match:
        raise ValueError("Missing packed IR filename")
    name = match[1].encode("ascii")
    expected = struct.pack("<IHHB", 8, 0, 1, len(name)) + name + b"\0"
    if size != 8 or data[fnt:fnt + names] != expected:
        raise ValueError("Expected only the packed IR file in NitroFS")
    start, end = struct.unpack_from("<II", data, fat)
    if not 0 < start < end <= len(data) or data[start:end] != (build / "assets" / match[1]).read_bytes():
        raise ValueError("Packed IR does not match the current generation")
    banner, = struct.unpack_from("<I", data, 0x68)
    title = data[banner + 0x240:banner + 0x340].decode("utf-16le").rstrip("\0")
    if title != f"Street Fighter Alpha 2\nDS demo {VERSION}":
        raise ValueError("Wrong demo version in launcher banner")
    if len(data) >= 4194304 or b"fat:/sfa2.sfc\0" not in data:
        raise ValueError("Expected the external-ROM player")
    heap = json.loads((build / "game/fit-final.json").read_text())["boot_heap"]
    if heap["need"] > heap["free"] or (build / "game/unresolved.txt").stat().st_size:
        raise ValueError("Check the final link and boot memory budget")


def main():
    player = (BUILD / "game" / PLAYER).read_bytes()
    check_player(player, BUILD)
    files = {PLAYER: player}
    for path in ["README.md", "RELEASE.md", "LICENSE", "NOTICES.md",
                 *(f"docs/screenshots/{name}.png" for name in SCREENSHOTS),
                 *(f"licenses/{name}" for name in LICENSES)]:
        files[path] = (ROOT / path).read_bytes()
    out = BUILD / "release"
    out.mkdir(exist_ok=True)
    with zipfile.ZipFile(out / ARCHIVE, "w") as archive:
        for name, content in files.items():
            entry = zipfile.ZipInfo(name)
            entry.external_attr = 0o100644 << 16
            archive.writestr(entry, content, compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)
    (out / PLAYER).write_bytes(player)
    checksums = "".join(f"{hashlib.sha256((out / name).read_bytes()).hexdigest()}  {name}\n"
                        for name in (ARCHIVE, PLAYER))
    (out / (PLAYER + ".sha256")).write_text(checksums)
    print(checksums, end="")


if __name__ == "__main__":
    main()
