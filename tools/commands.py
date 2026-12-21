"""Specialize only the verified C6 command-list tail jumps."""
import re
from pathlib import Path

expected = {'04f5', '0516', '051e', '0546', '054e', '059e', '05b6', '0816'}
seen = []
pattern = re.compile(r'    cpu_trace_block\(cpu, 0xc6([0-9a-f]{4})u\);\n'
                     r'    return sr_promoted_tail\(cpu, 0x095eu\);')


def reject(m):
    seen.append(m[1])
    return '''    {
    extern bool SfaCommandMiss(CpuState *);
    if (SfaCommandMiss(cpu)) return 0;
    }
''' + m[0]


for path in Path('build/gen').glob('promoted*_v2.c'):
    src = path.read_text()
    result = pattern.sub(reject, src)
    if result != src:
        path.write_text(result)
if sorted(seen) != sorted(expected):
    raise SystemExit(f'Unexpected command tail sites {seen}')
