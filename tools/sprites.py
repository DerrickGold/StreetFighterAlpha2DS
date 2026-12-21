"""Offer the two promoted OAM loops to the port, retaining scalar exits."""
from pathlib import Path
import re

sites = {'c05b6d': ('5b', '6f', 'false'), 'c05c93': ('5c', '95', 'true')}
seen = []
for path in Path('build/gen').glob('promoted*_v2.c'):
    src = path.read_text()
    for pc, (hi, lo, fighter) in sites.items():
        pattern = (rf'  B\d+: /\* \${pc} M1X0 \*/\n'
                   rf'    sp\[0\] = 0x{hi}u;\n    sp\[-1\] = 0x{lo}u;')
        def hook(match):
            seen.append(pc)
            return match[0].replace('    sp[0]', f'''    {{
    extern bool SfaSprites(CpuState *, uint8 *, unsigned, unsigned, bool);
    if (db == cpu->DB && d == cpu->D && SfaSprites(cpu, sp, x, y, {fighter})) return 0;
    }}
    sp[0]''')
        src = re.sub(pattern, hook, src)
    if src != path.read_text():
        path.write_text(src)
if sorted(seen) != sorted(sites):
    raise SystemExit(f'Unexpected promoted sprite loop sites {seen}')
