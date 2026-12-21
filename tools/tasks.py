"""Bind the two stack-switching RTS sites in the generated C0 scheduler."""
import re
from pathlib import Path

path = Path('build/gen/bankc0_v2.c')
src = path.read_text()
# Promoted execution may have already done TCS before re-entering C at PLP.
resume = re.compile(r'(  L_(0136_M1X1|0141_M0X0):\n)    sr_compact_run_cached_block\(cpu, [^\n]*0xC00136u\);\n(?=    \{ return sr_return_native\(cpu, _entry_s, _hrv, 0xc00144u,)')
src, restored = resume.subn(lambda m: m[1]+'    SfaRestore(cpu, '+('0' if m[2].startswith('0141') else '1')+');\n', src)
src, returns = re.subn(r'    \{ return sr_return_native\(cpu, _entry_s, _hrv, (0xc001(?:35|44)u), [^\n]+', r'    RecompStackPop(); return SfaSwitch(cpu, \1);', src)
if restored != 2 or returns != 4:
    raise SystemExit(f'unexpected scheduler layout ({restored} restores, {returns} switches)')
src = src.replace('#include "snesrecomp/game/cpu.h"', '''#include "snesrecomp/game/cpu.h"
extern void SfaRestore(CpuState *, int);
extern RecompReturn SfaSwitch(CpuState *, uint32);''',1)
path.write_text(src)
