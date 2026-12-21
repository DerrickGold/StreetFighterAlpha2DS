"""Check that jumps used by the round and stage tasks survived pruning."""
from pathlib import Path
import re

rom = Path("sfa2.sfc").read_bytes()
dispatch = Path("build/gen/dispatch_v2.c").read_text()
registry = {int(pc, 16): [v.strip() for v in slots.split(",")]
            for pc, slots in re.findall(r"\{ 0x([0-9a-fA-F]{6})u, \{ ([^}]+)\}", dispatch)}
required = set()

def table(start, count, mx):
    for offset in range(start, start + count*2, 2):
        at = offset & 0x3fffff
        target = (start & 0xff0000) | int.from_bytes(rom[at:at+2], "little")
        required.add((target, mx))

# A separate table arms each stage before its per-frame renderer runs.
table(0xc0b7c7, 20, 3)
table(0xc0b916, 20, 0)
table(0xc04803, 20, 2)
table(0xc0a46b, 5, 2)
table(0xc0aa48, 30, 2)
table(0xc0ab41, 4, 2)
table(0xc0ab98, 4, 2)
table(0xc0b234, 7, 2)
table(0xc067da, 25, 3)
table(0xd2c646, 4, 3)
table(0xc013dd, 6, 3)
table(0xc02abc, 4, 3)
table(0xc60a95, 5, 2)
table(0xc6df8f, 12, 2)
table(0xc561ad, 11, 2)
table(0xc56b20, 4, 2)
table(0xc56b40, 5, 2)
table(0xc56b76, 2, 2)
table(0xc56803, 5, 2)
table(0xc56c0f, 3, 2)
# The effect type table has empty slots. The PHY / RTS tables in
# data bank BF supply the low 16 bits of destinations in code bank C5.
for start, count in [(0x5c1db, 26), (0x1fe764, 12), (0x1fe8a4, 4)]:
    for at in range(start, start + 2*count, 2):
        low = int.from_bytes(rom[at:at+2], 'little')
        if low:
            required.add((0xc50000 | low, 2))
table(0xc62a73, 199, 2)
table(0xc611e2, 21, 2)
table(0xc04f9b, 8, 3)
table(0xc05001, 7, 0)
required.update([(0xc03567, 3), (0xc0b84a, 2), (0xc0b6b7, 0), (0xdadafc, 1), (0xdadb01, 1),
                 (0xc00a83, 2), (0xc00a83, 3), (0xc06208, 3), (0xc015f4, 3), (0xd2c1ab, 3)])
missing = [f"{pc:06X} M{mx>>1}X{mx&1}" for pc, mx in sorted(required)
           if pc not in registry or registry[pc][mx] == "NULL"]
if missing:
    raise SystemExit("Missing live targets " + ", ".join(missing))
print(f"Verified {len(required)} stage, action and task entries")
