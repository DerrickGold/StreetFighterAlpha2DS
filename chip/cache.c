// Immutable ROM and a fresh decoder per transfer make the physical offset
// and output length a complete key. Keep the latest small sprites in a
// circular arena. Never delay a large scene upload to populate the cache.
#include "poses.h"
#include <string.h>
#include <stdlib.h>

enum { ARENA = 24*1024, SLOTS = 48 };
typedef struct {
    uint32_t offset;
    uint16_t start, size;
} Entry;
static Entry entries[SLOTS];
static uint8_t arena[ARENA] __attribute__((aligned(4)));
static unsigned cursor, slot;
volatile unsigned g_sdd1_hits, g_sdd1_saved;

bool Sdd1Boot(const char *path, Sdd1Read *read, Sdd1Progress *progress)
{
    // Borrow the empty arena during extraction. No new boot allocation.
    memset(entries, 0, sizeof entries);
    slot = cursor = 0;
    return Sdd1PackInit(path, read, arena, progress);
}

static void append(void *dest, const uint8_t *data, unsigned bytes)
{
    uint8_t **next = dest;
    memcpy(*next, data, bytes);
    *next += bytes;
}

bool Sdd1Cached(uint32_t offset, unsigned bytes, Sdd1Read *read,
                Sdd1Write *write, void *target)
{
    if (bytes > 4096 && bytes <= 65535 && Sdd1PackActive()) {
        uint8_t *buffer = malloc(bytes);
        if (buffer) {
            bool loaded = Sdd1PackRead(offset, bytes, buffer);
            if (loaded) write(target, buffer, bytes);
            free(buffer);
            if (loaded) return true;
        }
    }
    if (!bytes || bytes > 4096)
        return Sdd1Decode(offset, bytes, read, write, target);
    for (unsigned i=0; i<SLOTS; ++i) {
        Entry e = entries[i];
        if (e.offset == offset && e.size == bytes) {
            ++g_sdd1_hits;
            g_sdd1_saved += bytes;
            write(target, arena + e.start, bytes);
            return true;
        }
    }
    if (cursor + bytes > ARENA) cursor = 0;
    for (unsigned i=0; i<SLOTS; ++i) {
        Entry *e = &entries[i];
        if (e->start < cursor + bytes && cursor < e->start + e->size)
            e->size = 0;
    }
    uint8_t *next = arena + cursor;
    if (!SfaPoseRead(offset, bytes, next) && !Sdd1PackRead(offset, bytes, next) &&
        !Sdd1Decode(offset, bytes, read, append, &next)) return false;
    entries[slot] = (Entry){offset, cursor, bytes};
    slot = (slot + 1) % SLOTS;
    write(target, arena + cursor, bytes);
    cursor = (cursor + bytes + 3u) & ~3u;
    return true;
}
