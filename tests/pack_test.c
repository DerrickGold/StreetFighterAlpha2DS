// Exercise first creation, reuse, exact-key matching and failure before DMA.
#include "sdd1.h"
#include "cache_file.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static uint8_t rom[4194304], output[1152], original[1152];
static unsigned reads, delivered;
static bool fetch(uint32_t offset, void *dest, size_t size)
{
    ++reads;
    if (offset > sizeof rom || size > sizeof rom - offset) return false;
    memcpy(dest, rom + offset, size);
    return true;
}
static bool reject(uint32_t offset, void *dest, size_t size)
{
    (void)offset; (void)dest; (void)size;
    assert(!"unexpected ROM read");
    return false;
}
static void collect(void *unused, const uint8_t *data, unsigned n)
{
    (void)unused;
    assert(n <= sizeof output - delivered);
    memcpy(output + delivered, data, n);
    delivered += n;
}
static void request(Sdd1Read *read_rom, unsigned size)
{
    delivered = 0;
    memset(output, 0xa5, sizeof output);
    assert(Sdd1Cached(0x130000, size, read_rom, collect, NULL));
    assert(delivered == size && !memcmp(output, original, size));
}
int main(int argc, char **argv)
{
    assert(argc == 3);
    FILE *cart = fopen(argv[1], "rb");
    assert(cart && fread(rom, 1, sizeof rom, cart) == sizeof rom);
    fclose(cart);
    const char *path = argv[2];
    assert(access(path, F_OK) != 0);
    assert(!Sdd1Boot(path, NULL, NULL));
    assert(Sdd1Decode(0x130000, sizeof output, fetch, collect, NULL));
    memcpy(original, output, sizeof output);
    // A wrong source must fail cleanly without publishing an incomplete file.
    rom[0x130000] ^= 0xff;
    assert(!Sdd1Boot(path, fetch, NULL) && access(path, F_OK) != 0);
    rom[0x130000] ^= 0xff;
    FILE *partial = fopen(path, "wb");
    assert(partial && fwrite(SFA_PENDING, 1, sizeof SFA_PENDING, partial) == sizeof SFA_PENDING);
    assert(!fclose(partial));
    assert(Sdd1Boot(path, fetch, NULL));
    assert(Sdd1Boot(path, reject, NULL));
    request(reject, sizeof output);
    request(reject, sizeof output);
    assert(g_pack_hits == 1 && !g_pack_errors);
    unsigned saved = reads;
    request(fetch, 113);
    assert(g_pack_misses == 1 && reads > saved);
    assert(!Sdd1Boot("", NULL, NULL));
    FILE *f = fopen(path, "r+b");
    assert(f && !fseek(f, 512, SEEK_SET));
    assert(fputc(original[0] ^ 1, f) >= 0 && !fclose(f));
    assert(Sdd1Boot(path, reject, NULL));
    request(fetch, sizeof output);
    assert(!Sdd1PackActive() && g_pack_errors == 1);
    f = fopen(path, "wb");
    assert(f && fputs("bad", f) >= 0 && !fclose(f));
    assert(!Sdd1Boot(path, reject, NULL));
    f = fopen(path, "rb");
    assert(f && fgetc(f) == 'b' && !fclose(f));
    assert(!unlink(path));
    puts("Cache generation, reuse, unknown length, corruption and truncated file passed");
}
