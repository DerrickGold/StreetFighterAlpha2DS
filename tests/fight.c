// Host checks for short-circuit paths and their original-code fallbacks.
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "snesrecomp/game/cpu.h"
#include "snesrecomp/game/runtime.h"
#include "snesrecomp/game_runtime.h"
#include "snes.h"
#include "recomp_hw.h"

bool SfaCommandMiss(CpuState *);
bool SfaSprites(CpuState *, uint8 *, unsigned, unsigned, bool);
bool SfaEmptyProjectiles(CpuState *, bool);
void SfaJoyBusy(void);

static uint8 ram[0x2000], before[sizeof ram], list[256];
static bool fail, observe;
static Snes machine;
Snes *g_snes = &machine;
SnesHardwareReadHook *g_snes_hardware_read_hook;
uint64_t g_main_cpu_cycles_estimate;
bool RtlGameEventEnabled(SrEventMask mask) { (void)mask; return observe; }
unsigned snes_skipSameStatusReads(Snes *s) { assert(s == &machine); return 6; }
bool RtlReadRom(uint32 offset, void *out, size_t n)
{
    assert(offset == 0x3c1235 && n <= sizeof list);
    if (fail) return false;
    memcpy(out, list, n);
    return true;
}
uint16 cpu_read16(CpuState *c, uint8 bank, uint16 addr)
{
    assert(c->PB == 0xc6 && bank == 0 && addr == 0xf150);
    return 0x7623;
}

static void command(void)
{
    memset(ram, 0, sizeof ram);
    CpuState c = {.ram=ram, .PB=0xc6, .Y=0x180, .m_flag=1};
    ram[0x29] = 7;
    ram[0x1c] = 0x50;
    ram[0x1d] = 0xf1;
    ram[0x79c] = 0xb3;
    memset(ram+0x881, 0xbb, 8);
    memcpy(before, ram, sizeof ram);
    assert(!SfaCommandMiss(&c));  // Direction matches. Execute full routine.
    assert(!memcmp(before, ram, sizeof ram));
    ram[0x79c] = 0xb1;
    ram[0x880] = 2;
    assert(!SfaCommandMiss(&c));  // Partial input in progress.
    ram[0x880] = 0;
    assert(SfaCommandMiss(&c));
    assert(c.A==0 && c.X==0x700 && c.Y==0 && c._flag_Z && c._flag_C);
    assert(ram[0x20]==0x80 && ram[0x21]==8 && ram[0xc]==0x23 && ram[3]==0x76);
    for (int i=0; i<8; ++i) assert(!ram[0x880+i]);
    assert(ram[0x888]==0xbb);
}

static void sprites(void)
{
    memset(ram, 0, sizeof ram);
    CpuState c = {.ram=ram, .DB=0xfc, .m_flag=1};
    uint8 *sp = ram+0x1eef;
    ram[0x0c] = 4;
    ram[0x0a] = 2;
    ram[0x0b] = 0x40;
    ram[2] = 32;
    for (int i=0; i<4; ++i) {
        list[i*4] = 0xfc;
        list[i*4+1] = 0xff;
        list[i*4+2] = 0x7f;
        list[i*4+3] = 1;
    }
    fail = true;
    memcpy(before, ram, sizeof ram);
    assert(!SfaSprites(&c, sp, 0, 0x1234, true));
    fail = false;
    assert(!SfaSprites(&c, sp, 0, 0xfff0, true));
    assert(!memcmp(before, ram, sizeof ram));
    assert(SfaSprites(&c, sp, 0, 0x1234, true));
    for (int i=0; i<4; ++i)
        assert(!memcmp(ram+0x15c0+i*4, (uint8[]){244,31,129,64}, 4));
    assert(c.A==255 && c._flag_Z && c._flag_V && !c._flag_C && c.X==16 && c.Y==0x1244);
    assert(ram[0x17c0]==255 && ram[0xdc]==1 && ram[0xdb]==4 && sp[-1]==16 && !sp[0]);
    ram[0x0c] = 1;
    ram[0xdb] = 127;
    ram[0xdc] = 31;
    assert(!SfaSprites(&c, sp, 508, 0x1234, true));  // non-local exit
    ram[0xdb] = ram[0xdc] = 0;
    ram[1] = 2;
    assert(SfaSprites(&c, sp, 0, 0x1234, true));
    assert(!ram[0xdb] && c._flag_C && c.A==516 && ram[0x0d]==1);
    assert(ram[0x15c0]==244 && ram[0x15c1]==1 && sp[0]==0x5c && sp[-1]==0x95);
    ram[0x0c] = 1;
    ram[1] = 0;
    list[3] = 0x10;
    assert(SfaSprites(&c, sp, 0, 0x1234, false));
    assert(ram[0x15c2]==127 && ram[0x15c3]==64 && ram[0xdb]==1);
    assert(sp[0]==0x5b && sp[-1]==0x6f);
}

int main(void)
{
    command();
    sprites();
    memset(ram, 0, sizeof ram);
    CpuState c = {.ram=ram, .m_flag=1};
    ram[0xfc0] = 1;
    assert(!SfaEmptyProjectiles(&c, false));
    assert(SfaEmptyProjectiles(&c, true) && c.X==0xf80 && c.A==0xf00);
    ram[0xfc0] = 0;
    assert(SfaEmptyProjectiles(&c, false) && c.X==0xfc0 && c.A==0x1000);
    ram[0xd40] = 1;
    assert(!SfaEmptyProjectiles(&c, true));
    observe = true;
    SfaJoyBusy();
    assert(!g_main_cpu_cycles_estimate);
    observe = false;
    SfaJoyBusy();
    assert(g_main_cpu_cycles_estimate == 6*RTL_HARDWARE_ACCESS_CYCLE_ESTIMATE);
    puts("Sprite, command, collision and controller tests passed");
}
