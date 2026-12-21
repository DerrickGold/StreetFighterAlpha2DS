// Borrow the top screen's empty bank A only during boot. No extra framebuffer.
#include "loading.h"
#include <nds.h>
#include <stdio.h>
#include <string.h>

#define COLOR(r,g,b) (0x8000 | RGB15(r,g,b))
enum {
    Ink = COLOR(1,2,5), Light = COLOR(31,31,28), Gold = COLOR(31,24,5),
    Coral = COLOR(30,5,5), Blue = COLOR(8,25,31), Muted = COLOR(18,21,26)
};
static bool visible, first_run;
static unsigned previous = ~0u;
static volatile uint16_t *const pixels = (volatile uint16_t *)BG_GFX;

// Five-bit rows. The large lettering uses the same glyphs with a shear.
static const uint8_t font[][7] = {
    {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{15,16,16,16,16,16,15},
    {30,17,17,17,17,17,30},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},
    {15,16,16,23,17,17,15},{17,17,17,31,17,17,17},{31,4,4,4,4,4,31},
    {7,2,2,2,2,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
    {17,27,21,21,17,17,17},{17,25,25,21,19,19,17},{14,17,17,17,17,17,14},
    {30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,20,18,17},
    {15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},
    {17,17,17,17,17,10,4},{17,17,17,21,21,27,17},{17,17,10,4,10,17,17},
    {17,17,10,4,4,4,4},{31,1,2,4,8,16,31},
    {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{30,1,1,14,16,16,31},
    {30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,16,30,1,1,30},
    {14,16,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},
    {14,17,17,15,1,1,14},{24,25,2,4,8,19,3},{1,1,2,4,8,16,16}
};

static void span(int x, int y, int width, uint16_t color)
{
    for (int i = 0; i < width; ++i) pixels[y*256+x+i] = color;
}

static void text(int x, int y, const char *str, int scale, uint16_t color)
{
    for (; *str; ++str, x += 6*scale) {
        char c = *str;
        if (c == ' ') continue;
        unsigned g = c >= 'A' && c <= 'Z' ? c-'A' :
                     c >= '0' && c <= '9' ? 26+c-'0' : c == '%' ? 36 : 37;
        for (int j = 0; j < 7*scale; ++j) {
            int lean = scale == 1 ? 0 : (7*scale-j)/4;
            uint16_t shade = color;
            if (color == Gold && scale > 1) shade = COLOR(31,29-j/2,12-j/3);
            for (int i = 0; i < 5; ++i)
                if (font[g][j/scale] & (16>>i))
                    span(x+i*scale+lean, y+j, scale, shade);
        }
    }
}

// Use the diagnostic panel's rows only, leaving its two log lines intact.
static void setup_notice(bool show)
{
    consoleSetWindow(NULL, 0, 0, 32, 22);
    consoleClear();
    if (show) {
        printf("\x1b[5;6H+------------------+"
               "\x1b[6;6H|   FIRST LAUNCH   |"
               "\x1b[7;6H+------------------+"
               "\x1b[10;2HPreparing graphics from your"
               "\x1b[11;3HROM. This may take a minute."
               "\x1b[14;3HFuture starts will use the"
               "\x1b[15;4Hfiles saved on this card.");
    }
    consoleSetWindow(NULL, 0, 22, 32, 2);
    first_run = show;
}

static void meter(unsigned stage, unsigned percent)
{
    static const char *const labels[] = {
        "VERIFYING ROM", "STAGE GRAPHICS", "FIGHTER POSES", "READY", "CHECK LOWER SCREEN"
    };
    unsigned id = stage*101 + percent;
    if (!visible || previous == id) return;
    previous = id;
    if (!first_run && (stage == 1 || stage == 2)) setup_notice(true);
    for (int y = 120; y < 181; ++y) span(0, y, 256, Ink);
    text(20, 121, labels[stage], 1, Light);
    char number[12];
    snprintf(number, sizeof number, "%3u%%", percent);
    if (stage != 4) text(213, 121, number, 1, Gold);
    for (int j = 0; j < 14; ++j) {
        int x = 21 + (13-j)/3;
        span(x, 136+j, 210, j == 0 || j == 13 ? Muted : COLOR(4,6,11));
        if (j < 2 || j > 11) continue;
        unsigned fill = 206*percent/100;
        span(x+2, 136+j, fill, j == 2 ? Light : j < 8 ? Gold : COLOR(31,14,3));
        for (int i = 10; i < 206; i += 11) span(x+2+i, 136+j, 1, Ink);
    }
    if (stage == 1 || stage == 2) {
        text(20, 161, stage == 1 ? "SETUP 1/2" : "SETUP 2/2", 1, Blue);
        text(129, 161, "KEEP POWER ON", 1, Muted);
    } else if (stage == 0) text(20, 161, "READING CARTRIDGE DATA", 1, Muted);
}

void SfaLoadingBegin(void)
{
    for (int y = 0; y < 192; ++y) {
        span(0,y,256,Ink);
        if (y < 108) {
            span(0,y,256,COLOR(2,3,7+y/16));
            int x = 172-y;
            span(x,y,39,COLOR(14,2,5));
            span(x+42,y,7,Coral);
            if (y >= 16 && y <= 91) {
                int w = y < 22 || y > 85 ? 185 : 221;
                span((256-w)/2, y, w, COLOR(3,4,9));
            }
            if (y%4 == 0) span(0,y,256,COLOR(2,3,7));
        }
    }
    text(43,28,"STREET FIGHTER",2,Ink);
    text(42,26,"STREET FIGHTER",2,Light);
    text(45,53,"ALPHA 2",4,Coral);
    text(43,50,"ALPHA 2",4,Gold);
    span(18,107,220,Coral);
    span(18,108,220,COLOR(12,2,5));
    REG_BG3CNT = BG_BMP16_256x256;
    REG_BG3PA = REG_BG3PD = 256;
    REG_BG3PB = REG_BG3PC = REG_BG3X = REG_BG3Y = 0;
    visible = true;
    meter(0, 0);
    videoSetMode(MODE_5_2D | DISPLAY_BG3_ACTIVE);
}

void SfaLoadingRom(unsigned bytes)
{
    if (bytes <= 4194304) meter(0, 100*bytes/4194304);
}

void SfaLoadingStage(unsigned n, unsigned total) { meter(1, 100*n/total); }
void SfaLoadingFighters(unsigned n, unsigned total) { meter(2, 100*n/total); }

void SfaLoadingEnd(int success)
{
    if (!visible) return;
    if (!success) { meter(4, 0); return; }
    if (first_run) setup_notice(false);
    meter(3, 100);
    videoSetMode(MODE_1_2D);
    REG_BG3CNT = 0;
    memset((void *)BG_GFX, 0, 256*192*2);
    visible = false;
}
