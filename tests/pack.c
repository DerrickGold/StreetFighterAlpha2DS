// The private NitroFS build runs the same first-launch writer as the DS.
#include "poses.h"
#include <stdio.h>
#include <string.h>
static uint8_t rom[4194304];
static bool fetch(uint32_t offset, void *dest, size_t size)
{
    if (offset > sizeof rom || size > sizeof rom - offset) return false;
    memcpy(dest, rom + offset, size);
    return true;
}
int main(int argc, char **argv)
{
    if (argc != 3 && argc != 4) return 2;
    FILE *f = fopen(argv[1], "rb");
    if (!f || fread(rom, 1, sizeof rom, f) != sizeof rom || fclose(f)) return 2;
#ifdef SFA_PRINT_TABLES
    extern void SfaPrintTables(Sdd1Read *);
    SfaPrintTables(fetch);
    return 0;
#else
    return !Sdd1Boot(argv[2], fetch, NULL) || (argc == 4 && !SfaPoseBoot(argv[3], fetch, NULL));
#endif
}
