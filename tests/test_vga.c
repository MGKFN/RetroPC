/* tests/test_vga.c -- emu/vgacard.c, the VGA in both PCs.  1.1.0.

   Part 1: a boot sector for each graphics mode sets it through the BIOS and
   draws with the BIOS and with the card's own registers: write modes 0, 1
   and 2, the bit mask, XOR, the latches, set/reset, the planes. The picture
   has to be the one whose checksum is in tests/gfx_boot.h. Those pictures
   were compared with QEMU's, 30 December 2026: the same in every pixel, but
   for the shape of a few letters in 10h (QEMU's BIOS has another 8x14 font).

   Part 2: the registers themselves. Part 3: nothing written to it, however
   wild, reads or draws outside its memory (this is built with ASAN). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pcbios.h"
#include "gfx_boot.h"

static int total, fails;
static void check(const char *what, int ok){ total++; if(!ok){ fails++; printf("  FAIL %s\n", what); } }

static uint32_t T;
static uint32_t ms(void *c){ (void)c; return T; }
static void rtc(void *c, int *y, int *mo, int *d, int *h, int *mi, int *s){ (void)c; *y = 2026; *mo = 12; *d = 30; *h = 9; *mi = 1; *s = 0; }
static const pc_host_t H = { ms, rtc };

static uint8_t px[VGA_MAX_W * VGA_MAX_H];
static unsigned crc_of(const vga_t *v, const uint8_t *b8, int *w, int *h){
    uint32_t pal[256]; unsigned c = ~0u;
    vga_size(v, w, h); vga_draw(v, b8, px, pal);
    for(int i = 0; i < *w * *h; i++) for(int s = 16; s >= 0; s -= 8){
        c ^= (pal[px[i]] >> s) & 255;
        for(int k = 0; k < 8; k++) c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0);
    }
    return ~c;
}
static void out(vga_t *v, int port, int idx, int val){ vga_out(v, (uint16_t)port, (uint8_t)idx); vga_out(v, (uint16_t)(port + 1), (uint8_t)val); }

int main(void){
    static pc_t p; static vga_t v;
    uint8_t *mem = malloc(EMU86_MEM), *fd = calloc(1, PC_FD_BYTES), *hd = calloc(1, PC_HD_BYTES), *b8 = calloc(1, 32768);
    char what[120]; int w, h; uint8_t a;
    printf("  the modes, drawn by boot sectors\n");
    for(unsigned m = 0; m < sizeof GFX / sizeof GFX[0]; m++){
        memcpy(fd, GFX[m].sector, 512); T = 0;
        pc_init(&p, mem, &H, 0, fd, PC_FD_BYTES, PC_FD_BYTES, hd, PC_HD_BYTES);
        pc_boot(&p);
        for(int i = 0; i < 120; i++){ T += 16; pc_run(&p, 100000); }
        unsigned c = crc_of(&p.vga, mem + 0xB8000, &w, &h);
        snprintf(what, sizeof what, "%s: %dx%d, crc %08x (want %dx%d %08x)", GFX[m].name, w, h, c, GFX[m].w, GFX[m].h, GFX[m].crc);
        check(what, vga_graphics(&p.vga) && w == GFX[m].w && h == GFX[m].h && c == GFX[m].crc);
    }

    printf("  its registers\n");
    check("mode 7Fh is not one it has", vga_set_mode(&v, 0x7F) == -1);
    vga_set_mode(&v, 3); check("mode 3 is text", !vga_graphics(&v));
    vga_set_mode(&v, 0x13); check("mode 13h is graphics", vga_graphics(&v));
    vga_out(&v, 0x3C8, 7); vga_out(&v, 0x3C9, 63); vga_out(&v, 0x3C9, 0); vga_out(&v, 0x3C9, 21);
    vga_out(&v, 0x3C7, 7); vga_in(&v, 0x3C9, &a); w = a; vga_in(&v, 0x3C9, &a); w = w * 64 + a; vga_in(&v, 0x3C9, &a); w = w * 64 + a;
    check("the DAC gives a colour back", w == (63 * 64 + 0) * 64 + 21);
    { uint32_t pal[256]; vga_wr(&v, 5, 7); vga_draw(&v, b8, px, pal); check("...and draws with it", pal[px[5]] == 0xFF0055); }
    vga_set_mode(&v, 0x12);
    out(&v, 0x3C4, 2, 5); vga_wr(&v, 0, 0xF0); out(&v, 0x3C4, 2, 15);
    out(&v, 0x3CE, 4, 0); a = vga_rd(&v, 0); out(&v, 0x3CE, 4, 1);
    check("the map mask picks the planes, the read map one of them", a == 0xF0 && vga_rd(&v, 0) == 0);
    out(&v, 0x3CE, 5, 8); out(&v, 0x3CE, 2, 5); out(&v, 0x3CE, 7, 15);
    check("read mode 1 compares colours", vga_rd(&v, 0) == 0xF0);
    vga_in(&v, 0x3DA, &a); vga_out(&v, 0x3C0, 0x21); vga_out(&v, 0x3C0, 0x3F); vga_in(&v, 0x3DA, &a);
    vga_out(&v, 0x3C0, 0x21); vga_in(&v, 0x3C1, &a);
    check("the attribute controller's one port takes the index, then the value", a == 0x3F);
    vga_tick(&v, 1000); vga_in(&v, 0x3DA, &a); w = a & 8;
    for(int i = 0; i < 64; i++) vga_in(&v, 0x3DA, &a);
    check("a vertical retrace comes and goes", w && !(a & 8));

    printf("  anything at all, written to it\n");
    srand(13);
    for(int t = 0; t < 1500; t++){
        uint32_t pal[256];
        static const int m[] = { 4, 6, 0xD, 0xE, 0x10, 0x11, 0x12, 0x13 };
        vga_set_mode(&v, m[rand() % 8]);
        for(int i = 0; i < 40; i++){ vga_out(&v, (uint16_t)(0x3B0 + rand() % 48), (uint8_t)rand()); vga_wr(&v, (uint32_t)rand() & 0xFFFF, (uint8_t)rand()); vga_rd(&v, (uint32_t)rand() & 0xFFFF); }
        vga_size(&v, &w, &h);
        if(w < 1 || h < 1 || w > VGA_MAX_W || h > VGA_MAX_H){ check("a size it can be drawn in", 0); break; }
        vga_draw(&v, b8, px, pal);
        for(int i = 0; i < 20; i++){ int x = rand() % 4000 - 1000, y = rand() % 4000 - 1000; vga_pset(&v, b8, (uint32_t)rand(), x, y, (uint8_t)rand()); vga_pget(&v, b8, (uint32_t)rand(), x, y); }
    }
    check("1,500 cards full of nonsense were drawn", 1);
    printf("%d/%d passed\n", total - fails, total);
    return fails != 0;
}
