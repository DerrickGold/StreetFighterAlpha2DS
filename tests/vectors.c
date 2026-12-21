#include "sdd1.h"
#include <string.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
uint8_t input[4096], output[514];
static void init(unsigned header)
{
    uint32_t x = 1234567;
    for (unsigned i=0; i<sizeof input; ++i) {
        x = x*1664525u + 1013904223u;
        input[i] = x >> 24;
    }
    input[127] = (input[127]&15) | header<<4;
}
uint32_t hash(void)
{
    uint32_t h = 2166136261u;
    for (unsigned i=0;i<sizeof output;++i) h=(h^output[i])*16777619u;
    return h;
}
// FNV-1a values from an independent Snes9x run on the synthetic input.
static const uint32_t expected[16] = {
    0xc149b225u, 0x6d128c96u, 0x3b26860cu, 0x2a283ee8u,
    0x802927dbu, 0x80dbcf3eu, 0xd1b907e0u, 0x622ffeddu,
    0xe00e52eau, 0x06547977u, 0x61fc55c7u, 0xcd30f3c4u,
    0x702b315bu, 0x67a46139u, 0xc0d63303u, 0x7b8cf6eau
};
static bool read_input(uint32_t offset, void *dest, size_t size)
{
    if (size > sizeof input || offset > sizeof input - size) return false;
    memcpy(dest, input+offset, size);
    return true;
}
static bool reject(uint32_t offset, void *dest, size_t size)
{
    (void)offset;
    (void)dest;
    (void)size;
    return false;
}
static void collect(void *target, const uint8_t *data, unsigned size)
{
    unsigned *at = target;
    if (size > sizeof output - *at) abort();
    memcpy(output+*at, data, size);
    *at += size;
}
int main(void)
{
    for (unsigned i=0; i<16; ++i) {
        unsigned at = 0;
        init(i);
        if (!Sdd1Decode(127, sizeof output, read_input, collect, &at)
                || at != sizeof output || hash() != expected[i]) {
            fprintf(stderr,"S-DD1 header %x failed (%08x)\n",i,hash());
            return 1;
        }
    }
    unsigned at=0;
    if (Sdd1Decode(sizeof input, 2, read_input, collect, &at) || at) return 1;
    // ROM contents remain fixed after init(15). Repeating this key
    // must be possible even if no more reads are permitted.
    if (!Sdd1Cached(127, sizeof output, read_input, collect, &at)
            || at != sizeof output || hash() != expected[15]) return 1;
    memset(output, 0, sizeof output);
    at = 0;
    if (!Sdd1Cached(127, sizeof output, reject, collect, &at)
            || at != sizeof output || hash() != expected[15]) return 1;
    at = 0;
    if (Sdd1Cached(127, 512, reject, collect, &at) || at) return 1;
    if (Sdd1Cached(128, sizeof output, reject, collect, &at) || at) return 1;
    puts("All 16 S-DD1 header modes, failed read and cache key tests passed");
    return 0;
}
