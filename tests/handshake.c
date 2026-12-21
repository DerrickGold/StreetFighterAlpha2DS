// Model the status ports, including a driver restart which drops the
// first request. Use the exact same control flow as the ARM9 upload code.
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

typedef struct {
    unsigned calls, writes, width, target, ready_at, retry_delay, batch;
    unsigned heartbeat, status, command;
} CpuState;
static CpuState *active;
static unsigned g_upload_retries;

static uint16_t reply(CpuState *s, unsigned width)
{
    assert(s->width == width);
    return ++s->calls >= s->ready_at ? s->target : s->status;
}

static uint16_t cpu_read16(CpuState *s, int bank, unsigned reg)
{
    assert(!bank && reg == 0x2140);
    return reply(s, 2);
}
static uint8_t cpu_read8(CpuState *s, int bank, unsigned reg)
{
    assert(!bank && (reg == 0x2140 || reg == 0x2143));
    return reg == 0x2143 ? s->heartbeat * (s->calls >> 13) : reply(s, 1);
}
static void cpu_write8(CpuState *s, int bank, unsigned reg, uint8_t command)
{
    assert(!bank && reg == 0x2140 && command == s->command);
    assert(++s->writes <= 2);
    if (s->writes == 2 && s->retry_delay)
        s->ready_at = s->calls + s->retry_delay;
}
static unsigned rtl_poll_apu_port_equal(unsigned port, unsigned width, uint16_t token, uint16_t *value)
{
    assert(port == 0 && token == active->target);
    if (!active->batch) return 0;
    for (unsigned i=1; i<=32; ++i)
        if ((*value = reply(active, width)) == token) return i;
    return 32;
}
#include "protocol.h"

int main(void)
{
    CpuState s;
    active = &s;
    for (unsigned batch=0; batch<=1; ++batch) {
        for (unsigned cmd=0xfc; cmd<=0xff; cmd+=3) {
            const CpuState start = {.batch=batch, .width=2, .command=cmd,
                .target=0xbbaa, .ready_at=UINT32_MAX, .heartbeat=1};
            s=start; s.ready_at=34301;
            assert(beginTransfer(&s, cmd) && s.calls==34301 && s.writes==1);
            s=start; s.retry_delay=24;
            assert(beginTransfer(&s, cmd) && s.calls==s.ready_at && s.writes==2);
            s=start; s.heartbeat=0;
            assert(!beginTransfer(&s, cmd) && s.writes==1);
            s=start; s.status=0xbb42;
            assert(!beginTransfer(&s, cmd) && s.writes==1);
            s=start;
            assert(!beginTransfer(&s, cmd) && s.writes==2);
        }
        for (unsigned t=1; t<=66; ++t) {
            s=(CpuState){.batch=batch, .width=1, .target=4, .ready_at=t};
            assert(waitReply(&s, 1, 4, 65)==(t<=65));
            assert(s.calls==(t<=65 ? t : 65));
        }
    }
    puts("Scalar and batched SPC acknowledgement tests passed");
}
