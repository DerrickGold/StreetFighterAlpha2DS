#ifndef SFA2_SDD1_H
#define SFA2_SDD1_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

// One fixed-source DMA. The source is a physical offset in the external ROM.
typedef bool Sdd1Read(uint32_t, void *, size_t);
typedef void Sdd1Write(void *, const uint8_t *, unsigned);
bool Sdd1Decode(uint32_t offset, unsigned bytes, Sdd1Read *read,
                Sdd1Write *write, void *target);
bool Sdd1Cached(uint32_t offset, unsigned bytes, Sdd1Read *read,
                Sdd1Write *write, void *target);
typedef void Sdd1Progress(unsigned, unsigned);
// Init is boot-only. A NULL reader opens an existing file without writing.
bool Sdd1PackInit(const char *, Sdd1Read *, uint8_t *, Sdd1Progress *);
bool Sdd1PackActive(void);
bool Sdd1PackRead(uint32_t, unsigned, uint8_t *);
bool Sdd1Boot(const char *, Sdd1Read *, Sdd1Progress *);
extern volatile unsigned g_pack_hits, g_pack_bytes, g_pack_misses, g_pack_errors;
#endif
