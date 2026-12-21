#include <assert.h>
#include <stdio.h>
#include "snesrecomp/apu_packets.h"

static void verify(double fraction)
{
    const double step = 16.0 / 7.0;
    SrApuPollPlan plan = sr_apu_poll_plan(fraction, step);
    unsigned elapsed = 0;
    for (unsigned n = 1; n <= 32; ++n) {
        fraction += step;
        unsigned whole = (unsigned)fraction;
        fraction -= whole;
        elapsed += whole;
        assert(whole == 2 + ((plan.long_polls >> (n - 1)) & 1u));
        uint64_t time = sr_apu_poll_time(plan, n);
        assert((time >> SR_APU_PACKET_PHASE_BITS) == elapsed);
        assert((double)(time & (SR_APU_PACKET_PHASE_UNIT-1)) / SR_APU_PACKET_PHASE_UNIT == fraction);
    }
}

int main(void)
{
    for (unsigned i=0; i<7; ++i)
        for (int j=-64; j<=64; ++j) {
            double phase = i / 7.0 + j * 0x1p-54;
            if (phase >= 0 && phase < 1) verify(phase);
        }
    verify(1.0 - 0x1p-53);
    uint32_t seed = 1;
    for (unsigned i=0; i<100000; ++i) {
        seed = seed * 1664525u + 1013904223u;
        verify(seed * 0x1p-32);
    }
    puts("All poll lengths matched scalar cycle counts and phase");
}
