#pragma once
#include <stdbool.h>
#include <stdint.h>

// Poll a stable target. Count actual emulated reads, including the scalar
// fallback when the runtime cannot batch at this boundary.
static bool waitReply(CpuState *cpu, unsigned width, uint16_t token, unsigned limit)
{
    while (limit) {
        uint16_t value;
        unsigned count = 0;
        if (limit >= 32)
            count = rtl_poll_apu_port_equal(0, width, token, &value);
        if (!count) {
            value = width == 2 ? cpu_read16(cpu, 0, 0x2140) : cpu_read8(cpu, 0, 0x2140);
            count = 1;
        }
        if (value == token) return true;
        limit -= count;
    }
    return false;
}

// The driver restarts at $0400 and clears its input ports via $F1. A
// request already on $F4 can disappear during that reset. Only repeat the
// initial request, before any data, after seeing the driver still ticking.
// The reply must come from the SPC, even on the retry.
static bool beginTransfer(CpuState *cpu, uint8_t command)
{
    cpu_write8(cpu, 0, 0x2140, command);
    if (waitReply(cpu, 2, 0xbbaa, 32768)) return true;
    uint8_t tick = cpu_read8(cpu, 0, 0x2143);
    if (waitReply(cpu, 2, 0xbbaa, 16384)) return true;
    if (cpu_read8(cpu, 0, 0x2143) != tick && cpu_read16(cpu, 0, 0x2140) == 0) {
        ++g_upload_retries;
        cpu_write8(cpu, 0, 0x2140, command);
    }
    return waitReply(cpu, 2, 0xbbaa, 65536);
}
