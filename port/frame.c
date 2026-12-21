#include "snesrecomp/game/cpu.h"
#include "snesrecomp/game/runtime.h"
#include "recomp_hw.h"
#include "snes.h"
#include "snesrecomp/game_runtime.h"
extern Snes *g_snes;

// This port's checkpoint only records the interrupted PC. The promoted
// C0:020C loop runs synchronously inside NMI, after input sampling.
// Keep the actual status read on each edge, including the final one.
void SfaJoyBusy(void)
{
    if (!g_snes || g_snes_hardware_read_hook ||
        RtlGameEventEnabled(SR_EVENT_MASK_REGISTER_ACCESS | SR_EVENT_MASK_EXECUTION_BLOCK))
        return;
    unsigned n = snes_skipSameStatusReads(g_snes);
    g_main_cpu_cycles_estimate += n * RTL_HARDWARE_ACCESS_CYCLE_ESTIMATE;
}

// No active projectile means no collision calls. Preserve the last
// iteration's scratch writes and the registers on the normal RTS path.
bool SfaEmptyProjectiles(CpuState *cpu, bool pairs)
{
    if (cpu->D || cpu->_flag_D) return false;
    uint8 *r = cpu->ram;
    // B12A compares each slot with later ones, so skips the last slot.
    unsigned end = pairs ? 0xfc0 : 0x1000;
    for (unsigned at = 0xc00; at < end; at += 0x40)
        if (r[at] & 1) return false;
    if (pairs) {
        r[0x12] = r[0x1a] = r[0x1e] = 0xc5;
        r[0x14] = 0xc0;
        r[0x15] = 0x0f;
        r[0] = r[0xf82];
        r[0x0c] = 0;
    }
    r[0x0e] = pairs;
    r[0x28] = end;
    r[0x29] = end >> 8;
    cpu->A = end & 0xff00;
    cpu->X = end - 0x40;
    cpu->m_flag = 1;
    cpu->x_flag = 0;
    cpu->_flag_N = cpu->_flag_C = cpu->_flag_V = 0;
    cpu->_flag_Z = 1;
    return true;
}
