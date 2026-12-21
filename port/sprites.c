// SFA2 C0:5C93 (fighters) and C0:5B6D (effects). Both lists store
// signed x/y offsets, a tile and attributes. Keep the exact scratch,
// stack and clipped OAM writes visible to subsequent guest routines.
#include "snesrecomp/game/cpu.h"
#include "snesrecomp/game/runtime.h"

static inline unsigned word(const uint8 *p) { return p[0] | (p[1] << 8); }
static inline void put(uint8 *p, unsigned v) { p[0] = v; p[1] = v >> 8; }

bool SfaSprites(CpuState *cpu, uint8 *sp, unsigned x, unsigned y, bool fighter)
{
    uint8 *r = cpu->ram;
    unsigned n = r[0x0c], slot = r[0xdb];
    // The last packed byte has a special non-local return. Leave the
    // entire list to the original code if that exit might be needed.
    if (cpu->D || cpu->_flag_D || !n || n > 64 || slot + n >= 128 ||
        x != slot * 4 || r[0xdc] != slot / 4 || sp < r + 0x17e1 || sp >= r + 0x2000 ||
        cpu->DB < 0xc0 || y + n * 4 >= 0x10000) return false;
    uint8 list[64*4];
    unsigned offset = ((cpu->DB & 63u) << 16) + y + 1;
    if (!RtlReadRom(offset, list, n*4)) return false;
    const unsigned flipX = fighter ? r[0x0b] & 0x40 : word(r+0x10);
    const unsigned flipY = fighter ? r[0x0b] & 0x80 : word(r+0x11);
    unsigned a = 0, carry = 0, overflow = 0;
    unsigned stack = 0;
    for (unsigned i = 0; i < n; ++i) {
        const uint8 *p = list + i*4;
        int dx = (int8_t)p[0], dy = (int8_t)p[1];
        unsigned large = (p[3] >> (fighter ? 0 : 4)) & 1;
        int size = large ? 16 : 8;
        stack = fighter ? 0x5c95 : 0x5b6f;
        if (fighter) r[0x0d] = large;
        put(r+8, -size);
        unsigned sx = (uint16)(word(r) + (flipX ? -size-dx : dx));
        uint8 *oam = r + 0x15c0 + slot*4;
        put(oam, sx);
        put(r+4, sx);
        a = (uint16)(sx + 16);
        overflow = ((sx ^ a) & a) >> 15;
        carry = 1;
        if (fighter && a >= 0x10f) continue;

        unsigned sy = (uint16)(word(r+2) + (flipY ? -size-dy : dy));
        put(oam+1, sy);
        a = (uint16)(sy + 15);
        overflow = ((sy ^ a) & a) >> 15;
        if (a >= 0xef) continue;

        unsigned tile = p[2] + (fighter ? r[0x0a] : 0);
        if (fighter) {
            overflow = ((p[2] ^ tile) & (r[0x0a] ^ tile) & 0x80) >> 7;
            r[0x0d] = 0;
        }
        oam[2] = tile;
        oam[3] = (p[3] & (fighter ? 0xc2 : 0xcf)) ^ r[0x0b];
        carry = (r[0xdd] >> 1) & 1;
        r[0xdd] = (r[0xdd] >> 2) | ((sx & 0x100) >> 2) | (large << 7);
        a = ++slot & 3;
        if (!a) {
            stack = slot*4;
            r[0x17c0 + r[0xdc]++] = a = r[0xdd];
            carry = 0;
        }
    }
    put(sp-1, stack);
    r[0xdb] = slot;
    r[0x0c] = 0;
    cpu->X = slot*4;
    cpu->Y = y + n*4;
    cpu->A = a;
    cpu->m_flag = 1;
    cpu->x_flag = 0;
    cpu->_flag_Z = 1;
    cpu->_flag_N = 0;
    cpu->_flag_C = carry;
    cpu->_flag_V = overflow;
    return true;
}
