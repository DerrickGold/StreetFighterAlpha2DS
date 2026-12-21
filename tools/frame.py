"""Bind projectile scans and supply the controller wait on older compilers."""
from pathlib import Path
import re


def bind_wait(match):
    if match[3]:
        return match[0]
    return match[1] + '    extern void SfaJoyBusy(void);\n    SfaJoyBusy();\n' + match[4]


count = 0
for path in Path('build/gen').glob('promoted*_v2.c'):
    orig = src = path.read_text()
    for pc, pairs in [('ae7a', 'false'), ('b12a', 'true')]:
        entry = f'    SR_PROMOTED_ENTERED(0x02c0{pc}u);'
        count += src.count(entry)
        src = src.replace(entry, entry+f'''
    extern bool SfaEmptyProjectiles(CpuState *, bool);
    if (SfaEmptyProjectiles(cpu, {pairs})) return 0;''')
    loop = re.compile(r'(  (B\d+): /\* \$c0020c M1X1 \*/\n'
                      r'    \{\n    const uint32 t\d+ = sr_promoted_read8\(cpu, 0xbf4212u\);\n'
                      r'(?:    [^\n]*\n){1,12}?    if \(c != 0\) \{\n)(    sr_promoted_poll_beam\([^\n]*\);\n)?(    goto \2;)')
    src, n = loop.subn(bind_wait, src)
    count += n
    if src != orig:
        path.write_text(src)
if count != 3:
    raise SystemExit(f'Unexpected frame HLE site count {count}')
