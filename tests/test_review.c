/* tests/test_review.c -- what a review of 1.1.0 found, each once.  1.1.0.

   ECX, ESI and EDI behind a 67h, BOUND with 32 bits, a graphics page that
   is not the one shown, a held Shift with characters between, and a PS/2
   port that was switched off. Built with ASAN. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pcbios.h"
#include "pc386.h"

static int total, fails;
static void check(const char *what, int ok){ total++; if(!ok) fails++; printf("  %s %s\n", ok ? "ok  " : "FAIL", what); }

static uint8_t  in8(void *c, uint16_t p){ (void)c; (void)p; return 0xFF; }
static void     out8(void *c, uint16_t p, uint8_t v){ (void)c; (void)p; (void)v; }
static int      bios(void *c, emu86_t *e, uint8_t v){ (void)c; (void)e; (void)v; return BIOS_DONE; }
static const emu86_host_t H = { in8, out8, bios };
static uint32_t T;
static uint32_t ms(void *c){ (void)c; return T; }
static void rtc(void *c, int *y, int *mo, int *d, int *h, int *mi, int *s){ (void)c; *y = 2026; *mo = 12; *d = 30; *h = 9; *mi = 1; *s = 0; }
static const pc_host_t PH = { ms, rtc };
static const pc386_host_t PH3 = { ms, rtc };

static uint8_t *mem;
static emu86_t e;
static uint32_t r32(int i){ return e.r[i] | (uint32_t)e.rh[i] << 16; }
static void set(int i, uint32_t v){ e.r[i] = (uint16_t)v; e.rh[i] = (uint16_t)(v >> 16); }
/* the code at 0100h, with a HLT behind it. ES is another segment */
static int run(const char *code, int n, uint32_t cx, uint32_t ax, int budget){
    emu86_reset(&e, mem, &H, 0);
    for(int i = 0; i < 4; i++) e.sr[i] = 0;
    e.sr[S_ES] = 0x2000; e.ip = 0x100; e.r[R_SP] = 0xF000;
    memcpy(mem + 0x100, code, (size_t)n); mem[0x100 + n] = 0xF4;
    set(R_CX, cx); set(R_AX, ax); set(R_DI, 0); set(R_BX, 0x500);
    return emu86_run(&e, (uint32_t)budget);
}
static void w32(uint32_t a, uint32_t v){ for(int i = 0; i < 4; i++) mem[a + (uint32_t)i] = (uint8_t)(v >> (8 * i)); }

static uint8_t got[64]; static int ngot;
static void keys_of(pc_t *p){                      /* the bytes a program that has INT 9 would read */
    ngot = 0;
    while(p->kq_head != p->kq_tail && ngot < 64){ got[ngot++] = (uint8_t)(p->keyq[p->kq_head] >> 8); p->kq_head = (p->kq_head + 1) % PC_KEYQ; }
}
static int same(const char *want){ int n = (int)strlen(want); return ngot == n && !memcmp(got, want, (size_t)n); }

int main(void){
    mem = calloc(1, EMU86_MEM);
    int r = run("\x67\xF3\xAA", 3, 0x10000, 0x5A, 100), all = 1;
    for(int i = 0; i < 0x10000; i++) all &= mem[0x20000 + i] == 0x5A;
    check("67 F3 AA: 65536 bytes from ECX, and EDI counts past 64 KB", r == EMU_HALT && all && r32(R_CX) == 0 && r32(R_DI) == 0x10000);
    run("\xF3\xAA", 2, 0x10003, 1, 100);
    check("F3 AA without it: CX alone, the upper half stays", r32(R_CX) == 0x10000 && r32(R_DI) == 3);
    r = run("\x67\xF3\xAA", 3, 0xFFFFFFFFu, 0, 20);
    check("four thousand million rounds give the host its turn", r == EMU_BUDGET && r32(R_CX) < 0xFFFFFFFFu && r32(R_CX) > 0xFF000000u);
    run("\x67\xE3\x02\xB0\x01\xF4", 6, 0x10000, 0, 100); check("67 E3: JECXZ looks at ECX", e.r[R_AX] == 1);
    run("\xE3\x02\xB0\x01\xF4", 5, 0x10000, 0, 100);     check("E3: JCXZ looks at CX", e.r[R_AX] == 0);
    run("\x67\xE2\x02\xB0\x01\xF4", 6, 0x10001, 0, 100); check("67 E2: LOOP counts ECX", e.r[R_AX] == 0 && r32(R_CX) == 0x10000);
    run("\xE2\x02\xB0\x01\xF4", 5, 0x10001, 0, 100);     check("E2: LOOP counts CX", e.r[R_AX] == 1 && r32(R_CX) == 0x10000);
    mem[5 * 4] = 0; mem[5 * 4 + 1] = 6; mem[5 * 4 + 2] = mem[5 * 4 + 3] = 0; mem[0x600] = 0xB3; mem[0x601] = 0x77; mem[0x602] = 0xF4;
    w32(0x500, 1); w32(0x504, 65537);
    run("\x66\x62\x07", 3, 0, 65536, 100); check("66 62: BOUND with 32 bits, inside", (e.r[R_BX] & 0xFF) == 0);
    run("\x66\x62\x07", 3, 0, 65538, 100); check("...and outside", (e.r[R_BX] & 0xFF) == 0x77);

    static pc_t p; uint8_t *fd = calloc(1, PC_FD_BYTES), *hd = calloc(1, PC_HD_BYTES);
    /* mode 0Dh; a pixel on page 1, colour 2, at 0,0; the same on page 0, colour 1; read page 1 back into 0600h */
    static const uint8_t boot[] = { 0xB8,0x0D,0,0xCD,0x10, 0xB8,2,0x0C, 0xBB,0,1, 0x31,0xC9, 0x31,0xD2, 0xCD,0x10,
        0xB8,1,0x0C, 0x31,0xDB, 0xCD,0x10, 0xB4,0x0D, 0xBB,0,1, 0xCD,0x10, 0xA2,0,6, 0xF4 };
    memcpy(fd, boot, sizeof boot); fd[510] = 0x55; fd[511] = 0xAA;
    pc_init(&p, mem, &PH, 0, fd, PC_FD_BYTES, PC_FD_BYTES, hd, PC_HD_BYTES); pc_boot(&p);
    for(int i = 0; i < 20; i++){ T += 16; pc_run(&p, 100000); }
    check("a pixel goes to the page asked for, not to the one shown", (p.vga.vram[0] & 0x80) && !(p.vga.vram[1] & 0x80) && (p.vga.vram[0x8001] & 0x80) && mem[0x600] == 2);

    pc_init(&p, mem, &PH, 0, fd, PC_FD_BYTES, PC_FD_BYTES, hd, PC_HD_BYTES);
    pc_scan(&p, 0x2A, 1); pc_key(&p, 'A'); pc_scan(&p, 0x0F, 1); keys_of(&p);
    check("Shift held: a capital lets it be", same("\x2A\x1E\x9E\x0F"));
    pc_key(&p, 'a'); keys_of(&p); check("...a small letter lets it go, and down again", same("\xAA\x1E\x9E\x2A"));
    pc_scan(&p, 0x2A, 0); keys_of(&p); pc_key(&p, 'A'); keys_of(&p); check("Shift not held: a capital brings its own", same("\x2A\x1E\x9E\xAA"));
    pc_scan(&p, 0x36, 1); keys_of(&p); pc_key(&p, '1'); keys_of(&p); check("the right Shift too", same("\xB6\x02\x82\x36"));

    static pc386_t q; uint8_t *m3 = malloc(4 << 20), b[8]; int n = 0; uint8_t st;
    pc386_init(&q, m3, 4 << 20, &PH3, 0);
    void *ctx = q.cpu.ctx;
#define OUT(P, V) q.cpu.host->out(ctx, P, V, 1)
#define IN(P) (uint8_t)q.cpu.host->in(ctx, P, 1)
    OUT(0x64, 0xD4); OUT(0x60, 0xF4); (void)IN(0x60);
    OUT(0x64, 0xA7); pc386_mouse(&q, 5, 3, 0); st = IN(0x64);
    check("the mouse's port switched off (A7): no packet", !(st & 1));
    OUT(0x64, 0xA8);
    while(n < 8 && (IN(0x64) & 1)) b[n++] = IN(0x60);
    check("...on again (A8): the movement comes", n == 3 && b[1] == 5 && b[2] == (uint8_t)-3);
    pc386_scan(&q, 0x2A, 1); pc386_key(&q, 'A'); pc386_scan(&q, 0x0F, 1);
    for(n = 0; n < 8 && (IN(0x64) & 1); ) b[n++] = IN(0x60);
    check("the 386: Shift held, a capital lets it be", n == 4 && !memcmp(b, "\x2A\x1E\x9E\x0F", 4));
    printf("%d/%d passed\n", total - fails, total);
    return fails != 0;
}
