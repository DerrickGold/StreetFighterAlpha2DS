// Exercise every pose, including unplayed moves, and every table pairing.
#include "poses.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static uint8_t rom[4194304];
static uint8_t got[SFA_POSE_LIMIT] __attribute__((aligned(4)));
static uint8_t expected[SFA_POSE_LIMIT];
static unsigned written;
static bool fetch(uint32_t offset, void *dest, size_t size)
{
    if (offset > sizeof rom || size > sizeof rom - offset) return false;
    memcpy(dest, rom+offset, size);
    return true;
}
static void append(void *target, const uint8_t *data, unsigned n)
{
    (void)target;
    assert(written+n <= sizeof expected);
    memcpy(expected+written, data, n);
    written += n;
}
static unsigned word(unsigned offset) { return rom[offset] | rom[offset+1]<<8; }
static unsigned verify(unsigned id)
{
    unsigned start = word(0x1fb618 + id*2);
    unsigned end = id == 18 ? 0x5983 : word(0x1fb5ee + id*2);
    unsigned count = 0;
    for (unsigned j = 0x50000+start; j < 0x50000+end; j += 6) {
        unsigned n = rom[j]*32, addr = word(j+1) | (rom[j+3]&63u)<<16;
        if (!n) continue;
        written = 0;
        assert(Sdd1Decode(addr, n, fetch, append, NULL));
        assert(written == n && SfaPoseRead(addr, n, got) && !memcmp(expected, got, n));
        ++count;
    }
    return count;
}
int main(int argc, char **argv)
{
    assert(argc == 3);
    FILE *f = fopen(argv[1], "rb");
    assert(f && fread(rom, 1, sizeof rom, f) == sizeof rom && !fclose(f));
    assert(access(argv[2], F_OK) != 0);
    assert(SfaPoseBoot(argv[2], fetch, NULL));
    assert(SfaPoseBoot(argv[2], NULL, NULL));
    unsigned total = 0, peak = 0;
    for (unsigned a = 0; a < SFA_FIGHTERS; ++a) {
        for (unsigned b = 0; b < SFA_FIGHTERS; ++b) {
            assert(SfaPosePair(a,b));
            if (g_pose_bytes > peak) peak = g_pose_bytes;
            total += verify(a) + verify(b);
        }
    }
    assert(!SfaPoseRead(0, 1, got));
    assert(g_pose_lz && g_pose_lz < g_pose_hits);
    assert(SfaPosePair(19,20) && SfaPosePair(21,0));
    assert(!SfaPosePair(22,0));
    assert(!SfaPoseBoot("", NULL, NULL));
    f = fopen(argv[2], "r+b");
    assert(f && !fseek(f, 512, SEEK_SET));
    int c = fgetc(f);
    assert(c >= 0 && !fseek(f, 512, SEEK_SET) && fputc(c^1, f) >= 0 && !fclose(f));
    assert(SfaPoseBoot(argv[2], NULL, NULL));
    assert(!SfaPosePair(1,0) && !g_pose_pair && !SfaPoseRead(0x200000, 1, got));
    assert(!unlink(argv[2]));
    printf("361 ordered pairings, %u pose requests, %u LZ10, peak %u bytes passed\n",
           total, g_pose_lz, peak);
    return 0;
}
