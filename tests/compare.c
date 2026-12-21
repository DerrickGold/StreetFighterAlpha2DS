#include "sdd1.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <string.h>
static uint8_t rom[4194304];
static unsigned total;
static bool fetch(uint32_t offset, void *out, size_t count) {
    if (offset > sizeof rom - count) return false;
    memcpy(out, rom+offset, count);
    return true;
}
static void compare(void *fp, const uint8_t *data, unsigned count) {
    for (unsigned i=0;i<count;++i,++total) {
        int expected=fgetc(fp);
        if (expected != data[i]) {
            fprintf(stderr,"at %u expected %02x got %02x\n",total,expected,data[i]);
            exit(1);
        }
    }
}
int main(int argc,char **argv) {
    if(argc!=4 && argc!=5) return 2;
    FILE *cart=fopen(argv[1],"rb"), *log=fopen(argv[2],"r"), *data=fopen(argv[3],"rb");
    if(!cart || !log || !data || fread(rom,1,sizeof rom,cart)!=sizeof rom) return 2;
    bool disk = argc == 5 && strcmp(argv[4], "cached") != 0;
    if (disk && !Sdd1Boot(argv[4], NULL, NULL)) return 2;
    unsigned offset,count,n=0;
    char line[200];
    while(fgets(line,sizeof line,log)) {
        if(sscanf(line,"%*d %*x %*x %x %u",&offset,&count)!=2 ||
           !(argc==4 ? Sdd1Decode : Sdd1Cached)(offset,count,fetch,compare,data)) return 1;
        ++n;
    }
    extern volatile unsigned g_sdd1_hits;
    printf("%u transfers, %u bytes, %u hits\n",n,total,g_sdd1_hits);
    if (disk) {
        printf("%u from disk, %u missing, %u errors\n", g_pack_hits, g_pack_misses, g_pack_errors);
        if (g_pack_errors || g_pack_misses || g_pack_hits + g_sdd1_hits != n) return 1;
    }
    return !n || fgetc(data)!=EOF;
}
