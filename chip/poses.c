// US C5 fighter animation directory. The two active fighters have
// immutable, complete tables until the next match. No I/O on lookup.
#include "poses.h"
#include "cache_file.h"
#include <string.h>
#include <unistd.h>
#ifdef __NDS__
#include <nds.h>
#include "snesds_shared.h"
#endif

enum { KiB = 1024, FIRST = 256*KiB, SECOND = 120*KiB, LIMIT = FIRST+SECOND+80*KiB,
       MAX_RECORDS = 256, RAW = 1u << 31, ADDR = 0x3fffff };
typedef struct { uint32_t offset, size, hash; } Table;
typedef struct { uint32_t source, position; } Entry;
typedef struct { unsigned base, count; Entry keys[MAX_RECORDS+1]; } Bank;
static Bank active[2];
static int file = -1;
volatile unsigned g_pose_pair, g_pose_bytes, g_pose_hits, g_pose_lz;

#ifdef __NDS__
_Static_assert(SNESDS_ROM_PRIMARY_BYTES + SECOND == SNESDS_STOCK_ROM_CACHE_SIZE,
               "Pose storage must fit above the primary ROM pages");
_Static_assert(SNESDS_STOCK_PACKED_IR && SNESDS_STOCK_ROM_CACHE2_SIZE == FIRST &&
               SNESDS_ROM_SECONDARY_BYTES == 0,
               "Pose storage owns the second ROM cache run");
#if SNESDS_ARM7_PCM_BANK_D || SNESDS_VIDEO_M7_VRAM_G || SNESDS_TOUCH_MENU || SNESDS_3D_TEXTURES || SNESDS_VIDEO_SPLIT_LCD
#error The pose cache requires free LCDC banks G and I
#endif
// ROM pages retain the first 72 KiB above ARM9 video staging. The
// original OBJ table uses only the first 16 KiB of E. C/D stay on ARM7.
static uint8_t *const work = (uint8_t *)(SNESDS_SHARED_ARM7 - FIRST);
#define EXTRA ((uint8_t *)(SNESDS_STOCK_ROM_CACHE_ADDR + SNESDS_ROM_PRIMARY_BYTES))
#else
static uint8_t work[FIRST] __attribute__((aligned(4)));
static uint8_t extra[LIMIT-FIRST] __attribute__((aligned(4)));
#define EXTRA extra
#endif

// All boundaries and accesses are words. Byte stores to DS VRAM are ignored.
static void copy_region(unsigned at, uint8_t *p, unsigned size, bool load)
{
    while (size) {
        unsigned end;
        uint8_t *base;
        if (at < FIRST) { end = FIRST; base = work + at; }
#ifdef __NDS__
        else if (at < FIRST+SECOND) { end = FIRST+SECOND; base = EXTRA + (at-FIRST); }
        else if (at < LIMIT-32*KiB) {
            end = LIMIT-32*KiB;
            base = (uint8_t *)SPRITE_GFX + 16*KiB + (at-FIRST-SECOND);
        } else if (at < LIMIT-16*KiB) {
            end = LIMIT-16*KiB;
            base = (uint8_t *)VRAM_G + (at-(LIMIT-32*KiB));
        } else { end = LIMIT; base = (uint8_t *)VRAM_I + (at-(LIMIT-16*KiB)); }
#else
        else { end = LIMIT; base = EXTRA + (at-FIRST); }
#endif
        unsigned n = size < end-at ? size : end-at;
        if (at < FIRST+SECOND) {
            if (load) memcpy(base, p, n);
            else memcpy(p, base, n);
        } else {
            volatile uint32_t *v = (volatile uint32_t *)base;
            for (unsigned i = 0; i < n; i += 4) {
                uint32_t word;
                if (load) { memcpy(&word, p+i, 4); *v++ = word; }
                else { word = *v++; memcpy(p+i, &word, 4); }
            }
        }
        at += n; p += n; size -= n;
    }
}

// Each six-byte descriptor contains the tile count, 24-bit source and
// destination. The directory at DF:B618 gives the first records. The
// next character starts with an animation-index map, not more records.
static const uint16_t ends[SFA_FIGHTERS] = {
    0x03eb,0x07b9,0x0e30,0x11bd,0x165c,0x1a80,0x1eeb,0x23c3,0x2825,0x2f44,
    0x32ce,0x371a,0x3aeb,0x3fef,0x44c2,0x4927,0x4dd9,0x54ac,0x5983
};

static unsigned directory(Bank *out, unsigned id, Sdd1Read *rom)
{
    uint8_t bytes[6];
    if (!rom(0x1fb618 + id*2, bytes, 2)) return 0;
    unsigned start = bytes[0] | bytes[1]<<8, n = 0;
    if (start >= ends[id] || (ends[id]-start)%6) return 0;
    for (unsigned k = start; k < ends[id]; k += 6) {
        if (!rom(0x50000+k, bytes, 6)) return 0;
        if (!bytes[0]) continue;
        unsigned a = bytes[1] | bytes[2]<<8 | (bytes[3]&63u)<<16;
        if (bytes[0]*32 > SFA_POSE_LIMIT || bytes[3] < 0xc0) return 0;
        unsigned key = a | (unsigned)bytes[0]<<22, i = 0;
        while (i < n && (out->keys[i].source & ADDR) < a) ++i;
        if (i < n && (out->keys[i].source & ADDR) == a) {
            if (out->keys[i].source < key) out->keys[i].source = key;
            continue;
        }
        if (n == MAX_RECORDS) return 0;
        memmove(out->keys+i+1, out->keys+i, (n-i)*sizeof(Entry));
        out->keys[i].source = key;
        ++n;
    }
    return n;
}

static void collect(void *dest, const uint8_t *data, unsigned n)
{
    uint8_t **p = dest;
    memcpy(*p, data, n);
    *p += n;
}

// DS LZ10 blocks, independently seekable. Hash chains and the decoder
// scratch live in the second reservation only while building a new file.
static unsigned bucket(const uint8_t *p)
{
    return (p[0]*257u + p[1]*17u + p[2]) & 4095;
}
static unsigned encode(const uint8_t *src, unsigned n, uint8_t *dst)
{
    int16_t *head = (int16_t *)(EXTRA+4096), *prev = head+4096;
    memset(head, 0xff, 4096*sizeof *head);
    unsigned end = 4;
    dst[0] = 0x10; dst[1] = n; dst[2] = n >> 8; dst[3] = 0;
    for (unsigned i = 0; i < n;) {
        unsigned flags = end++;
        dst[flags] = 0;
        for (unsigned mask = 128; mask && i < n; mask >>= 1) {
            unsigned best = 1, dist = 0, tries = 12;
            if (i+2 < n) {
                for (int j = head[bucket(src+i)]; j >= 0 && tries; j = prev[j], --tries) {
                    unsigned k = 0;
                    while (k < 18 && i+k < n && src[j+k] == src[i+k]) ++k;
                    if (k >= 3 && k > best) { best = k; dist = i-j-1; }
                    if (best == 18) break;
                }
            }
            if (best == 1) dst[end++] = src[i];
            else {
                dst[flags] |= mask;
                dst[end++] = ((best-3)<<4) | (dist>>8);
                dst[end++] = dist;
            }
            for (unsigned j = i; j < i+best && j+2 < n; ++j) {
                unsigned h = bucket(src+j);
                prev[j] = head[h]; head[h] = j;
            }
            i += best;
        }
    }
    while (end & 3) dst[end++] = 0;
    if (end >= n) { memcpy(dst, src, n); return n | RAW; }
    return end;
}

static uint32_t digest(uint32_t hash, const uint8_t *data, unsigned bytes)
{
    for (unsigned i = 0; i < bytes; i += 4) {
        uint32_t word;
        memcpy(&word, data+i, 4);
        hash = (hash ^ word) * 16777619u;
    }
    return hash;
}

static unsigned build_table(unsigned id, Sdd1Read *rom, Sdd1Progress *progress)
{
    Bank *b = active;
    unsigned count = directory(b, id, rom);
    if (!count) return 0;
    unsigned used = 4 + (count+1)*sizeof(Entry);
    for (unsigned i = 0; i < count; ++i) {
        if (progress && !(i & 7)) progress(id*count+i, SFA_FIGHTERS*count);
        unsigned key = b->keys[i].source, n = (key>>22)*32;
        uint8_t *p = EXTRA;
        if (used > FIRST-4096 || !Sdd1Decode(key & ADDR, n, rom, collect, &p)) return 0;
        unsigned size = encode(EXTRA, n, work+used);
        b->keys[i].position = used | (size & RAW);
        used += size & ~RAW;
    }
    b->keys[count] = (Entry){0, used};
    memcpy(work, &count, 4);
    memcpy(work+4, b->keys, (count+1)*sizeof(Entry));
    while (used % 512) work[used++] = 0;
    return used;
}

#ifdef SFA_PRINT_TABLES
#include <stdio.h>
void SfaPrintTables(Sdd1Read *rom)
{
    unsigned pos = 512;
    puts("// Generated from the verified US ROM by tests/pack.c with SFA_PRINT_TABLES.");
    puts("static const Table tables[SFA_FIGHTERS] = {");
    for (unsigned i = 0; i < SFA_FIGHTERS; ++i) {
        unsigned size = build_table(i, rom, NULL);
        if (!size) return;
        printf("    {%u, %u, 0x%08xu},\n", pos, size, digest(2166136261u, work, size));
        pos += size;
    }
    printf("};\n#define POSE_FILE_BYTES %uu\n", pos);
}
#else
#include "pose_index.inc"
#define MAGIC "SFA2-poses-v1"
static bool open_tables(const char *path)
{
    char id[sizeof MAGIC];
    int fd = open(path, O_RDONLY);
    if (fd < 0) return false;
    if (read(fd, id, sizeof id) != sizeof id || memcmp(id, MAGIC, sizeof id) ||
        lseek(fd, 0, SEEK_END) != POSE_FILE_BYTES) {
        close(fd);
        return false;
    }
    file = fd;
    return true;
}

void SfaPoseReset(void)
{
    g_pose_pair = g_pose_bytes = 0;
    active[0].count = active[1].count = 0;
}

bool SfaPoseBoot(const char *path, Sdd1Read *rom, Sdd1Progress *progress)
{
    SfaPoseReset();
    if (file >= 0) close(file);
    file = -1;
#ifdef __NDS__
    vramSetBankG(VRAM_G_LCD);
    vramSetBankI(VRAM_I_LCD);
#endif
    if (open_tables(path)) return true;
    if (!rom) return false;
    int fd = SfaCreateCache(path);
    if (fd < 0) return false;
    memset(work, 0, 512);
    memcpy(work, SFA_PENDING, sizeof SFA_PENDING);
    if (progress) progress(0, SFA_FIGHTERS);
    bool ok = write(fd, work, 512) == 512;
    for (unsigned i = 0; ok && i < SFA_FIGHTERS; ++i) {
        unsigned n = build_table(i, rom, progress);
        ok = n == tables[i].size && digest(2166136261u, work, n) == tables[i].hash &&
             write(fd, work, n) == (ssize_t)n;
        if (ok && progress) progress(i+1, SFA_FIGHTERS);
    }
    if (ok) ok = lseek(fd, 0, SEEK_SET) == 0 && write(fd, MAGIC, sizeof MAGIC) == sizeof MAGIC;
    if (close(fd)) ok = false;
    if (!ok) { unlink(path); return false; }
    return open_tables(path);
}

// Validate BIOS lengths and backreferences once, while loading the table.
// Host tests also expand each block here as an independent consumer.
static bool check_lz(const uint8_t *src, unsigned len, unsigned size, uint8_t *out)
{
    if (len < 4 || src[0] != 0x10 || src[3] || (src[1] | (unsigned)src[2]<<8) != size)
        return false;
    unsigned i = 4, j = 0;
    while (j < size) {
        if (i >= len) return false;
        unsigned flags = src[i++];
        for (unsigned m = 128; m && j < size; m >>= 1) {
            if (i >= len) return false;
            if (flags & m) {
                if (i+1 >= len) return false;
                unsigned n = 3 + (src[i]>>4), back = 1 + ((src[i]&15u)<<8) + src[i+1];
                if (back > j || n > size-j) return false;
                i += 2;
                if (out) for (unsigned k = j; k < j+n; ++k) out[k] = out[k-back];
                j += n;
            } else {
                if (out) out[j] = src[i];
                ++i; ++j;
            }
        }
    }
    return (i+3u)/4 == len/4;
}

static uint8_t block[4096] __attribute__((aligned(4)));
static uint8_t output[SFA_POSE_LIMIT] __attribute__((aligned(4)));

static bool load(Bank *b, unsigned id, unsigned base)
{
    Table t = tables[id];
    if (t.size > LIMIT-base || lseek(file, t.offset, SEEK_SET) != (off_t)t.offset) return false;
    unsigned hash = 2166136261u;
    for (unsigned i = 0; i < t.size;) {
        unsigned n = t.size-i < sizeof block ? t.size-i : sizeof block;
        if (read(file, block, n) != (ssize_t)n) return false;
        hash = digest(hash, block, n);
        copy_region(base+i, block, n, true);
        i += n;
    }
    if (hash != t.hash) return false;
    b->base = base;
    copy_region(base, (uint8_t *)&b->count, 4, false);
    if (!b->count || b->count > MAX_RECORDS) return false;
    copy_region(base+4, (uint8_t *)b->keys, (b->count+1)*sizeof(Entry), false);
    for (unsigned i = 0; i < b->count; ++i) {
        Entry *e = b->keys+i;
        unsigned pos = e->position & ~RAW, end = e[1].position & ~RAW;
        unsigned size = (e->source>>22)*32;
        if (end <= pos || end > t.size || (pos|end)&3 || end-pos > size ||
            size > SFA_POSE_LIMIT || ((e->position & RAW) && end-pos != size)) return false;
        if (!(e->position & RAW)) {
            copy_region(base+pos, block, end-pos, false);
            if (!check_lz(block, end-pos, size, NULL)) return false;
        }
    }
    return true;
}

static void expand(const Entry *e, unsigned base, uint8_t *out)
{
    unsigned pos = e->position & ~RAW;
    unsigned len = (e[1].position & ~RAW) - pos;
    copy_region(base+pos, block, len, false);
    if (e->position & RAW) memcpy(out, block, len);
    else {
#ifdef __NDS__
        swiDecompressLZSSWram(block, out);
#else
        check_lz(block, len, (e->source>>22)*32, out);
#endif
    }
}

// Expand backwards so no destination clobbers a still-packed record.
// Keep enough space for each table's header and its sector rounding.
static unsigned unpacked(const Bank *b)
{
    if (!b->count) return 0;
    unsigned n = b->keys[0].position & ~RAW;
    for (unsigned i = 0; i < b->count; ++i) n += (b->keys[i].source>>22)*32;
    return (n+511u) & ~511u;
}

static void unpack(Bank *b, unsigned base)
{
    if (!b->count) return;
    unsigned end = b->keys[0].position & ~RAW;
    for (unsigned i = 0; i < b->count; ++i) end += (b->keys[i].source>>22)*32;
    for (unsigned i = b->count; i--;) {
        Entry *e = b->keys+i;
        unsigned size = (e->source>>22)*32;
        expand(e, b->base, output);
        e[1].position = end | RAW;
        end -= size;
        copy_region(base+end, output, size, true);
    }
    b->keys[0].position = end | RAW;
    b->base = base;
}


bool SfaPosePair(unsigned left, unsigned right)
{
    // The ROM directory aliases special variants 19, 20 and 21.
    static const uint8_t alias[] = {17, 2, 0};
    if (left >= SFA_FIGHTERS && left < 22) left = alias[left-SFA_FIGHTERS];
    if (right >= SFA_FIGHTERS && right < 22) right = alias[right-SFA_FIGHTERS];
    if (file < 0 || left >= SFA_FIGHTERS || right >= SFA_FIGHTERS) return false;
    unsigned pair = 0x10000 | left<<8 | right;
    if (g_pose_pair == pair) return true;
    SfaPoseReset();
    unsigned used = tables[left].size;
    if (!load(active, left, 0) || (right != left && !load(active+1, right, used))) {
        SfaPoseReset();
        close(file);
        file = -1;
        return false;
    }
    if (left != right) used += tables[right].size;
    unsigned first = unpacked(active), both = first + unpacked(active+1);
    if (both <= LIMIT) {
        unpack(active+1, first);
        unpack(active, 0);
        used = both;
    }
    g_pose_bytes = used;
    g_pose_pair = pair;
    return true;
}

bool SfaPoseRead(uint32_t offset, unsigned bytes, uint8_t *dest)
{
    if (!g_pose_pair || !bytes || bytes > SFA_POSE_LIMIT) return false;
    for (unsigned side = 0; side < 2; ++side) {
        const Bank *b = active+side;
        unsigned lo = 0, hi = b->count;
        while (lo < hi) {
            unsigned mid = (lo+hi)/2;
            if ((b->keys[mid].source & ADDR) < offset) lo = mid+1;
            else hi = mid;
        }
        if (lo >= b->count) continue;
        const Entry *e = b->keys+lo;
        unsigned size = (e->source>>22)*32;
        if ((e->source & ADDR) != offset || bytes > size) continue;
        if (e->position & RAW) {
            if (bytes&3) {
                copy_region(b->base+(e->position & ~RAW), output, size, false);
                memcpy(dest, output, bytes);
            } else copy_region(b->base+(e->position & ~RAW), dest, bytes, false);
        } else {
            ++g_pose_lz;
            if (bytes == size) expand(e, b->base, dest);
            else {
                expand(e, b->base, output);
                memcpy(dest, output, bytes);
            }
        }
        ++g_pose_hits;
        return true;
    }
    return false;
}

#endif
