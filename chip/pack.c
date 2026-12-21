// Disk tier of the immutable S-DD1 cache. Only the verified US dump
// supplies data. The index contains no graphics or file-supplied offsets.
#include "sdd1.h"
#include "cache_file.h"
#include <string.h>
#include <unistd.h>

typedef struct {
    uint32_t offset;
    uint16_t size, sector;
    uint32_t checksum;
} Asset;
#include "assets.inc"

enum { COUNT = sizeof assets / sizeof *assets, SECTOR = 512, CHUNK = 4096 };
static int pack = -1;
volatile unsigned g_pack_hits, g_pack_bytes, g_pack_misses, g_pack_errors;

static uint32_t checksum(uint32_t h, const uint8_t *p, unsigned size)
{
    while (size >= 4) {
        uint32_t word;
        memcpy(&word, __builtin_assume_aligned(p, 4), sizeof word);
        h = (h ^ word) * 16777619u;
        p += 4;
        size -= 4;
    }
    if (size) {
        uint32_t word = 0;
        memcpy(&word, p, size);
        h = (h ^ word) * 16777619u;
    }
    return h;
}

typedef struct {
    int fd;
    uint8_t *buffer;
    unsigned used;
    uint32_t hash;
    bool failed;
} Builder;

static void flush(Builder *b)
{
    if (!b->failed && write(b->fd, b->buffer, b->used) != (ssize_t)b->used)
        b->failed = true;
    b->used = 0;
}

static void append(void *dest, const uint8_t *data, unsigned size)
{
    Builder *b = dest;
    // Sdd1Decode emits 128-byte aligned blocks and one final tail.
    b->hash = checksum(b->hash, data, size);
    memcpy(b->buffer + b->used, data, size);
    b->used += size;
    if (b->used == CHUNK) flush(b);
}

static bool generate(int fd, Sdd1Read *read_rom, uint8_t *scratch, Sdd1Progress *progress)
{
    Builder b = { .fd = fd, .buffer = scratch };
    memset(scratch, 0, SECTOR);
    memcpy(scratch, SFA_PENDING, sizeof SFA_PENDING);
    if (progress) progress(0, COUNT);
    if (write(fd, scratch, SECTOR) != SECTOR) return false;
    for (unsigned i = 0; i < COUNT; ++i) {
        const Asset *a = assets + i;
        // Shorter outputs from this address are prefixes of the longest.
        if (i + 1 < COUNT && a->offset == a[1].offset) continue;
        b.hash = 2166136261u;
        if (!Sdd1Decode(a->offset, a->size, read_rom, append, &b) ||
            b.failed || b.hash != a->checksum) return false;
        if (b.used) {
            unsigned padding = (0u - b.used) & (SECTOR - 1);
            memset(scratch + b.used, 0, padding);
            b.used += padding;
            flush(&b);
            if (b.failed) return false;
        }
        if (progress) progress(i+1, COUNT);
    }
    // A partial generation never has a valid header.
    return lseek(fd, 0, SEEK_CUR) == PACK_BYTES && lseek(fd, 0, SEEK_SET) == 0 &&
           write(fd, PACK_VERSION, sizeof PACK_VERSION) == sizeof PACK_VERSION;
}

static bool open_pack(const char *path)
{
    char version[sizeof PACK_VERSION];
    int fd = open(path, O_RDONLY);
    if (fd < 0) return false;
    if (read(fd, version, sizeof version) != sizeof version ||
        memcmp(version, PACK_VERSION, sizeof version) || lseek(fd, 0, SEEK_END) != PACK_BYTES) {
        close(fd);
        return false;
    }
    pack = fd;
    return true;
}

bool Sdd1PackInit(const char *path, Sdd1Read *read_rom, uint8_t *scratch, Sdd1Progress *progress)
{
    if (pack >= 0) close(pack);
    pack = -1;
    if (open_pack(path)) return true;
    if (!read_rom || !scratch) return false;
    int fd = SfaCreateCache(path);
    if (fd < 0) return false;
    bool ok = generate(fd, read_rom, scratch, progress);
    if (close(fd)) ok = false;
    if (!ok) {
        unlink(path);
        return false;
    }
    return open_pack(path);
}

bool Sdd1PackActive(void) { return pack >= 0; }

// dest is aligned private storage. Do not send any bytes to a DMA
// destination until the complete transfer has passed its checksum.
bool Sdd1PackRead(uint32_t offset, unsigned size, uint8_t *dest)
{
    if (pack < 0) return false;
    unsigned lo = 0, hi = COUNT;
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        const Asset *a = assets + mid;
        if (a->offset < offset || (a->offset == offset && a->size < size)) lo = mid+1;
        else hi = mid;
    }
    if (lo == COUNT || assets[lo].offset != offset || assets[lo].size != size) {
        ++g_pack_misses;
        return false;
    }
    const Asset *a = assets + lo;
    off_t pos = a->sector * SECTOR;
    if (lseek(pack, pos, SEEK_SET) != pos || read(pack, dest, size) != (ssize_t)size ||
        checksum(2166136261u, dest, size) != a->checksum) {
        ++g_pack_errors;
        close(pack);
        pack = -1;
        return false;
    }
    ++g_pack_hits;
    g_pack_bytes += size;
    return true;
}
