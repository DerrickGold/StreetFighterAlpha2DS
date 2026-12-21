// Bank C7 uses the same byte handshake for the SPC program, track data
// and samples. Keep the real driver on ARM7. Send the first payload byte
// through the IPL and stream the rest while the SPC waits for a command.
#include "snesrecomp/game/cpu.h"
#include "snesds.h"
#include "recomp_hw.h"
#include "snesrecomp/game/runtime.h"
#include "snesrecomp/apu_packets.h"
#include "snesrecomp/platform_hooks.h"
#include <stdio.h>
#include <stdlib.h>

volatile unsigned g_upload_bytes, g_upload_batches;

volatile unsigned g_upload_retries;
#include "protocol.h"

static RecompReturn begin(CpuState *cpu, uint8_t command)
{
    if (!beginTransfer(cpu, command)) {
        printf("SPC start %02x timeout\n", command);
        abort();
    }
    // PHP ... LDA #$BBAA / SEP #$20 / LDA #$CC / STA $8C / PLP / RTS.
    cpu->A = 0xbbcc;
    cpu->ram[0x8c] = 0xcc;
    cpu->S += 2;
    return RECOMP_RETURN_NORMAL;
}

RecompReturn SfaBeginProgram(CpuState *cpu) { return begin(cpu, 0xff); }
RecompReturn SfaBeginSlot(CpuState *cpu) { return begin(cpu, 0xfc); }

static void ack(CpuState *cpu, uint8_t token)
{
    if (waitReply(cpu, 1, token, 65536)) return;
    printf("SPC token %02x timeout\n", token);
    abort();
}

static uint8_t send(CpuState *cpu, unsigned size, uint16_t dest, uint8_t command)
{
    cpu_write16(cpu, 0, 0x2142, dest);
    cpu_write8(cpu, 0, 0x2141, 1);
    cpu_write8(cpu, 0, 0x2140, command);
    ack(cpu, command);
    const uint8_t first = 0;
    cpu_write8(cpu, 0, 0x2141, cpu_read8(cpu, cpu->DB, cpu->Y++));
    cpu_write8(cpu, 0, 0x2140, first);
    g_upload_bytes += size;
#ifndef SFA_PACKET_REFERENCE
    // Use a real one-byte IPL block, then fill the tail directly while
    // the SPC waits for token 1. Token 4 starts the next command. A new
    // command always supplies its own destination, including execute.
    ack(cpu, 0);
    if (cpu->DB < 0xc0 || dest < 0x100 || (unsigned)dest + size > 65536u) {
        printf("Unsupported SPC block %02x:%04x + %u to %04x\n",
               cpu->DB, cpu->Y, size, dest);
        abort();
    }
    for (unsigned left = size-1; left;) {
        uint8_t buf[512];
        unsigned n = left < sizeof buf ? left : sizeof buf;
        if (n > 65536u - cpu->Y) n = 65536u - cpu->Y;
        unsigned offset = ((cpu->DB & 0x3fu) << 16) | cpu->Y;
        if (!RtlReadRom(offset, buf, n)) abort();
        SnesDs_Apu7WriteAram(dest + size - left, buf, n);
        cpu->Y += n;
        left -= n;
        ++g_upload_batches;
    }
    return 4;
#else
    uint8_t token = first;
    for (unsigned left = size-1; left;) {
        unsigned n = left > SR_APU_PACKET_WORDS ? SR_APU_PACKET_WORDS : left;
        uint16_t data[SR_APU_PACKET_WORDS];
        for (unsigned i=0; i<n; ++i)
            data[i] = cpu_read8(cpu, cpu->DB, (uint16_t)(cpu->Y+i));
        SrApuPacketReply reply;
        if (RtlApuTransferIplBytes(token, data, n, &reply) && reply.count) {
            token += reply.count;
            cpu->Y += reply.count;
            left -= reply.count;
            ++g_upload_batches;
        } else {
            ack(cpu, token);
            cpu_write8(cpu, 0, 0x2141, data[0]);
            cpu_write8(cpu, 0, 0x2140, ++token);
            ++cpu->Y;
            --left;
        }
    }
    ack(cpu, token);
    // CMP left carry set. ADC #3 retries with the new carry on zero.
    return (uint8_t)(token+4) ? (uint8_t)(token+4) : 4;
#endif
}

enum Upload { PROGRAM, SLOT, SAMPLE };
static RecompReturn upload(CpuState *cpu, enum Upload kind)
{
    uint8_t token = cpu->ram[0x8c];
    for (;;) {
        uint16_t size = cpu_read16(cpu, cpu->DB, cpu->Y);
        if (!size) {
            if (kind == SAMPLE) abort();
            cpu->A = token;
            break;
        }
        uint16_t dest;
        if (kind == PROGRAM) {
            dest = cpu_read16(cpu, cpu->DB, cpu->Y + 2);
        } else {
            cpu_write16(cpu, 0, 0x86, size);
            if (kind == SLOT) dest = cpu_read16(cpu, 0xc7, 0x04cd + 2*cpu->ram[0x8f]);
            else {
                dest = cpu_read16(cpu, 0, 0x8a);
                cpu_write16(cpu, 0, 0x8a, dest + size);
            }
        }
        cpu->Y += 4;
        token = send(cpu, size, dest, token);
        cpu->X = 0;
        if (kind == SAMPLE) {
            cpu->A = token | ((uint16_t)cpu_read8(cpu, cpu->DB, (uint16_t)(cpu->Y-1)) << 8);
            break;
        }
    }
    cpu->ram[0x8c] = token;
    cpu->S += 2; // paired JSR, saved status restored by PLP
    return RECOMP_RETURN_NORMAL;
}

RecompReturn SfaProgram(CpuState *cpu) { return upload(cpu, PROGRAM); }
RecompReturn SfaSlot(CpuState *cpu) { return upload(cpu, SLOT); }
RecompReturn SfaSample(CpuState *cpu) { return upload(cpu, SAMPLE); }
