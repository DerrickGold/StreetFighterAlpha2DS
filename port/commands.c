// C6:095E -> 097D -> 1058. For a new command the first direction
// mismatch clears the slot and returns zero. Leave partial commands,
// matches, other banks and nonstandard task layouts to the guest.
#include "snesrecomp/game/cpu.h"
#include <string.h>

bool SfaCommandMiss(CpuState *cpu)
{
    if (cpu->PB != 0xc6 || cpu->D || cpu->_flag_D ||
        ((cpu->DB & 0x40) && cpu->DB != 0x7e)) return false;
    uint8 *r = cpu->ram;
    unsigned base = r[0x28] | (r[0x29] << 8);
    unsigned slot = base + cpu->Y;
    unsigned table = r[0x1c] | (r[0x1d] << 8);
    if (base < 0x100 || base >= 0x1400 || cpu->Y < 0x100 || slot > 0x15b8 ||
        r[slot] || table < 0xf000 || table >= 0xfffe) return false;
    unsigned input = r[base + 0x9c] & 15;
    unsigned cmd = cpu_read16(cpu, cpu->DB, table);
    if ((cmd & 15) == input) return false;

    r[0x20] = slot;
    r[0x21] = slot >> 8;
    r[2] = r[0x0c] = cmd;
    r[3] = r[0x0d] = cmd >> 8;
    r[0] = r[1] = 0;
    memset(r + slot, 0, 8);
    cpu->X = base;
    cpu->A = cpu->Y = 0;
    cpu->m_flag = 1;
    cpu->x_flag = 0;
    cpu->_flag_C = (cmd & 15) > input;
    cpu->_flag_N = cpu->_flag_V = 0;
    cpu->_flag_Z = 1;
    return true;
}
