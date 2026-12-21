#include "sdd1.h"
#include "snes.h"
#include "ppu.h"
#include "snesrecomp/game/runtime.h"
#include <stdio.h>
#include <stdlib.h>

static uint8_t regs[8] = {0,0,0,0,0,1,2,3};
volatile unsigned g_sdd1_transfers, g_sdd1_bytes;

void Sdd1Set(unsigned n, uint8_t value)
{
    // This build translates code for the reset bank map only.
    if (n >= 4 && value != n - 4) {
        printf("Unexpected S-DD1 bank %u=%u\n", n, value);
        abort();
    }
    regs[n] = value;
}

uint8_t Sdd1Get(unsigned n) { return regs[n]; }

static void toVram(void *target, const uint8_t *block, unsigned count)
{
    ppu_dmaVramFast(((Snes *)target)->ppu, block, count, 1);
}

static void toWram(void *target, const uint8_t *block, unsigned count)
{
    for (unsigned i=0; i<count; ++i) snes_writeBBus(target, 0x80, block[i]);
}

bool Sdd1Transfer(Snes *snes, unsigned index, DmaChannel *ch)
{
    unsigned bit = 1u << index;
    if (!(regs[0] & regs[1] & bit)) return false;
    Sdd1Write *sink = NULL;
    if (ch->bAdr == 0x18 && ch->mode == 1) sink = toVram;
    if (ch->bAdr == 0x80 && ch->mode == 0) sink = toWram;
    unsigned offset = ((ch->aBank & 63u) << 16) | ch->aAdr;
    unsigned size = ch->size ? ch->size : 65536u;
    if (!sink || !ch->fixed || ch->fromB || ch->aBank < 0xc0 ||
        !Sdd1Cached(offset, size, RtlReadRom, sink, snes)) {
        printf("S-DD1 DMA %u failed\n%02x:%04x to %02x mode %u\n",
               index, ch->aBank, ch->aAdr, ch->bAdr, ch->mode);
        abort();
    }
    regs[1] &= ~bit;
    ++g_sdd1_transfers;
    g_sdd1_bytes += size;
    return true;
}
