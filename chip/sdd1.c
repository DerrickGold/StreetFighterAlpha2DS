// Decoder based on Andreas Naive's S-DD1 description and state table.
// https://wiki.superfamicom.org/s-dd1
#include "sdd1.h"

// A context is (probability state * 2 + prediction). Both successors
// already include the updated prediction. One aligned load supplies
// the order and both successors, with no separate predictor lookup.
#define NEXT(k, common, rare, flip, bit) \
    ((k) | ((2u*(common) + (bit)) << 8) | ((2u*(rare) + ((bit) ^ (flip))) << 16))
#define STEP(k,c,r,f) NEXT(k,c,r,f,0), NEXT(k,c,r,f,1)
static const uint32_t evolution[] = {
    STEP(0, 25, 25, 1), STEP(0, 2, 1, 1), STEP(0, 3, 1, 0),
    STEP(0, 4, 2, 0), STEP(0, 5, 3, 0), STEP(1, 6, 4, 0),
    STEP(1, 7, 5, 0), STEP(1, 8, 6, 0), STEP(1, 9, 7, 0),
    STEP(2, 10, 8, 0), STEP(2, 11, 9, 0), STEP(2, 12, 10, 0),
    STEP(2, 13, 11, 0), STEP(3, 14, 12, 0), STEP(3, 15, 13, 0),
    STEP(3, 16, 14, 0), STEP(3, 17, 15, 0), STEP(4, 18, 16, 0),
    STEP(4, 19, 17, 0), STEP(5, 20, 18, 0), STEP(5, 21, 19, 0),
    STEP(6, 22, 20, 0), STEP(6, 23, 21, 0), STEP(7, 24, 22, 0),
    STEP(7, 24, 23, 0), STEP(0, 26, 1, 0), STEP(1, 27, 2, 0),
    STEP(2, 28, 4, 0), STEP(3, 29, 8, 0), STEP(4, 30, 12, 0),
    STEP(5, 31, 16, 0), STEP(6, 32, 18, 0), STEP(7, 24, 22, 0),
};
#undef STEP
#undef NEXT

typedef struct {
    uint32_t offset;
    Sdd1Read *read;
    unsigned left, pos, end, current;
    uint8_t input[128];
    bool failed;
    uint8_t state[32];
    // A run belongs to the Golomb order. Different contexts consume it.
    unsigned run[8];
    unsigned history[8], upper, lower;
} Stream;

// Low k bits of a Golomb suffix arrive least significant bit first.
static const uint8_t reversed[128] = {
    0, 64, 32, 96, 16, 80, 48, 112, 8, 72, 40, 104, 24, 88, 56, 120,
    4, 68, 36, 100, 20, 84, 52, 116, 12, 76, 44, 108, 28, 92, 60, 124,
    2, 66, 34, 98, 18, 82, 50, 114, 10, 74, 42, 106, 26, 90, 58, 122,
    6, 70, 38, 102, 22, 86, 54, 118, 14, 78, 46, 110, 30, 94, 62, 126,
    1, 65, 33, 97, 17, 81, 49, 113, 9, 73, 41, 105, 25, 89, 57, 121,
    5, 69, 37, 101, 21, 85, 53, 117, 13, 77, 45, 109, 29, 93, 61, 125,
    3, 67, 35, 99, 19, 83, 51, 115, 11, 75, 43, 107, 27, 91, 59, 123,
    7, 71, 39, 103, 23, 87, 55, 119, 15, 79, 47, 111, 31, 95, 63, 127,
};

// A request consumes 1..7 bits. Fetch only on demand, including at
// the end of the final cartridge page.
static inline unsigned take(Stream *s, unsigned count)
{
    if (s->left < count) {
        if (s->pos == s->end) {
            s->pos = 0;
            s->end = sizeof s->input - s->offset % sizeof s->input;
            if (!s->read(s->offset, s->input, s->end)) {
                s->failed = true;
                return 0;
            }
            s->offset += s->end;
        }
        s->current = (s->current << 8) | s->input[s->pos++];
        s->left += 8;
    }
    s->left -= count;
    return (s->current >> s->left) & ((1u << count) - 1);
}

static __attribute__((noinline)) unsigned refill(Stream *s, unsigned k)
{
    // Consume at most eight bits. Look ahead only inside the loaded
    // block. At its edge a one-bit run may finish the entire transfer.
    if (s->left < 8 && s->pos < s->end) {
        s->current = (s->current << 8) | s->input[s->pos++];
        s->left += 8;
    }
    unsigned n = 2u << k;
    if (s->left >= 8) {
        unsigned prefix = s->current >> (s->left - 8);
        --s->left;
        if (!(prefix & 128)) return n;
        s->left -= k;
        return n - 1 - ((2u * reversed[prefix & 127]) & (n - 1));
    }
    if (!take(s, 1)) return n;
    return n - 1 - (k ? 2 * (reversed[take(s, k)] >> (7-k)) : 0);
}

static inline unsigned pixel(Stream *s, unsigned context)
{
    unsigned state = s->state[context];
    unsigned step = evolution[state];
    unsigned k = step & 7;
    unsigned run = s->run[k];
    if (!run) run = refill(s, k);
    if (run > 2) {
        s->run[k] = run - 2;
        return state & 1;
    }
    s->run[k] = 0;
    s->state[context] = run == 1 ? step >> 16 : step >> 8;
    return (state ^ run) & 1;
}

static inline unsigned context(Stream *s, unsigned history)
{
    return ((history & s->upper) >> 5) | (history & s->lower);
}

bool Sdd1Decode(uint32_t offset, unsigned bytes, Sdd1Read *read,
                Sdd1Write *write, void *target)
{
    Stream stream = { .offset = offset, .read = read };
    Stream *s = &stream;
    unsigned h = take(s, 4);
    static const unsigned upper[] = {0x1c0, 0x180, 0xc0, 0x180};
    static const unsigned pairMask[] = {0, 6, 2, 0};
    s->upper = upper[h & 3];
    s->lower = (h & 3) == 3 ? 3 : 1;
    unsigned layout = h >> 2;
    uint8_t block[128] __attribute__((aligned(4)));
    while (bytes) {
        unsigned count = bytes < sizeof block ? bytes : sizeof block;
        // The pair sequence restarts every 64 bytes, histories persist.
        for (unsigned i = 0; i < count;) {
            if (layout == 3) {
                unsigned data = 0;
                for (unsigned j = 0; j < 8; ++j) {
                    unsigned past = s->history[j];
                    unsigned bit = pixel(s, ((j & 1) << 4) | context(s, past));
                    s->history[j] = past * 2 + bit;
                    data |= bit << j;
                }
                block[i++] = data;
            } else {
                unsigned plane = (i >> 3) & pairMask[layout];
                // The last eight bits of each history are the output.
                // Keep both in registers while consuming this plane pair.
                unsigned a = s->history[plane], b = s->history[plane+1];
                for (unsigned j = 0; j < 8; ++j) {
                    a = a * 2 + pixel(s, context(s, a));
                    b = b * 2 + pixel(s, 16 | context(s, b));
                }
                s->history[plane] = a;
                s->history[plane+1] = b;
                block[i++] = a;
                if (i < count) block[i++] = b;
            }
        }
        if (s->failed) return false;
        write(target, block, count);
        bytes -= count;
    }
    return true;
}
