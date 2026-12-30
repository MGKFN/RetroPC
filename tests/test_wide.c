/* tests/test_wide.c -- 32-bit registers on the 8086 side.  1.1.0.

   cpu86.c runs 66h and 67h now, as MikeOS and other 16-bit programs for a
   386 use them. The same instruction exists on cpu386.c without the prefix,
   and that one is checked against this machine's own processor
   (tests/test_emu386.c). So: random instructions, random registers, run on
   both, and every register, the flags and 64 KB of memory must agree. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "emu86.h"
#include "emu386.h"

#define N 120000
static uint8_t m16[EMU86_MEM], m32[0x110000];
static uint8_t  in8(void *c, uint16_t p){ (void)c; (void)p; return 0xFF; }
static void     out8(void *c, uint16_t p, uint8_t v){ (void)c; (void)p; (void)v; }
static int      bios(void *c, emu86_t *e, uint8_t v){ (void)c; (void)e; (void)v; return BIOS_DONE; }
static const emu86_host_t h16 = { in8, out8, bios };
static uint32_t rnd(void){ return ((uint32_t)rand() << 16) ^ (uint32_t)rand() ^ ((uint32_t)rand() << 30); }
static uint32_t val(void){
    static const uint32_t e[] = { 0, 1, 2, 0x7F, 0x80, 0xFFFF, 0x10000, 0x7FFFFFFF, 0x80000000u, 0xFFFFFFFFu, 0xFFFF0000u };
    return rand() % 3 ? rnd() : e[rand() % 11];
}

static uint8_t code[24]; static int n;
static void b(int v){ code[n++] = (uint8_t)v; }
static void d(uint32_t v){ for(int i = 0; i < 4; i++) b((int)(v >> (i * 8))); }
/* a mod/rm with this reg: a register, or memory through EBX/ESI/a SIB */
static void modrm(int reg, int mem){
    if(!mem){ b(0xC0 | reg << 3 | (rand() % 4 == 3 ? 7 : rand() % 3)); return; }     /* eax ecx edx edi */
    switch(rand() % 5){
    case 0: b(reg << 3 | 3); break;                                   /* [ebx]        */
    case 1: b(0x40 | reg << 3 | 6); b(rand() % 128); break;           /* [esi+d8]     */
    case 2: b(0x80 | reg << 3 | 3); d((uint32_t)rand() % 0x1000); break;
    case 3: b(reg << 3 | 4); b((rand() % 3) << 6 | 6 << 3 | 3); break;/* [ebx+esi*n]  */
    default: b(reg << 3 | 5); d(0x3000 + (uint32_t)rand() % 0x1000); break;
    }
}

int main(void){
    int bad = 0, faults = 0, kinds[32] = { 0 };
    emu86_t a; cpu386_t c;
    srand(386);
    for(uint32_t i = 0; i < 0x10000; i++) m16[i] = m32[i] = (uint8_t)rand();
    for(int t = 0; t < N; t++){
        uint32_t r[8], fl, mask = 0xFFFFFFFFu, fm = X_CF | X_PF | X_ZF | X_SF | X_OF | X_AF;
        int k = rand() % 24, mem = rand() & 1, rep = 0;
        n = 0;
        for(int i = 0; i < 8; i++) r[i] = val();
        r[3] = 0x2000 + (uint32_t)rand() % 0x1000; r[6] = 0x2000 + (uint32_t)rand() % 0x1000; r[4] = 0xF000;
        fl = (rnd() & fm) | 2;
        kinds[k]++;
        switch(k){
        case 0: b(1 | (rand() % 8) << 3 | (rand() & 1) << 1); modrm(rand() % 3, mem); break;
        case 1: b(0x81); modrm(rand() % 8, mem); d(val()); break;
        case 2: b(0x83); modrm(rand() % 8, mem); b(rand()); break;
        case 3: case 4: { int op = rand() % 8, cnt = rand() % 32;
            if(op == 6) op = 7;
            if(k == 3){ b(0xC1); modrm(op, mem); b(cnt); }
            else { r[1] = (r[1] & ~0xFFu) | (uint32_t)cnt; b(0xD3); modrm(op, mem); }
            fm = cnt ? cnt == 1 ? fm & ~X_AF : fm & ~(X_AF | X_OF) : fm; break; }
        case 5: { int op = rand() % 6; if(op == 1) op = 0; b(0xF7); modrm(op, mem); if(!op) d(val()); if(op >= 4) fm = X_CF | X_OF; break; }
        case 6: { int op = 6 + (rand() & 1); r[1] = val() | 0x1000; r[2] = op == 7 ? 0 : r[2] % (r[1] & 0x7FFFFFFF ? r[1] : 1);
            r[0] &= 0x7FFFFFFF; b(0xF7); b(0xC1 | op << 3); fm = 0; break; }
        case 7: b(0x69); modrm(rand() % 3, mem); d(val()); fm = X_CF | X_OF; break;
        case 8: b(0x0F); b(0xAF); modrm(rand() % 3, mem); fm = X_CF | X_OF; break;
        case 9: { int cnt = 1 + rand() % 31; b(0x0F); b(rand() & 1 ? 0xA4 : 0xAC); modrm(rand() % 3, mem); b(cnt); fm &= ~(X_AF | X_OF); break; }
        case 10: { static const uint8_t o[] = { 0xB6, 0xB7, 0xBE, 0xBF }; b(0x0F); b(o[rand() % 4]); modrm(rand() % 3, mem); break; }
        case 11: b(0x0F); b(rand() & 1 ? 0xBC : 0xBD); modrm(2, 0); if(!r[code[2] & 7]) r[code[2] & 7] = 1; fm = X_ZF; break;
        case 12: b(0x0F); b(0xBA); modrm(4 + rand() % 4, mem); b(rand() % 32); fm = X_CF; break;
        case 13: b(0x40 + rand() % 3 + (rand() & 1) * 8); break;
        case 14: b(0x50 + rand() % 8); break;
        case 15: b(0x58 + rand() % 3); break;
        case 16: b(0x87); modrm(rand() % 3, mem); break;
        case 17: b(rand() & 1 ? 0x89 : 0x8B); modrm(rand() % 3, mem); break;
        case 18: b(0x8D); modrm(rand() % 3, 1); break;
        case 19: b(rand() & 1 ? 0x98 : 0x99); break;
        case 20: b(0xC7); modrm(0, mem); d(val()); break;
        case 21: case 22: { static const uint8_t o[] = { 0xA5, 0xAB, 0xAD, 0xAF, 0xA7 };
            r[7] = 0x4000 + (uint32_t)rand() % 0x1000; r[1] = (uint32_t)rand() % 9; rep = k == 22; if(rep) b(0xF3); b(o[rand() % 5]); break; }
        case 23: b(0x05 + (rand() % 8) * 8); d(val()); break;
        }
        b(0xF4);
        (void)mask;
        /* the 386, flat */
        cpu386_reset(&c, m32, sizeof m32, 0, 0);
        cpu386_flat(&c, 0x1000);
        memcpy(m32 + 0x1000, code, (size_t)n);
        for(int i = 0; i < 8; i++) c.r[i] = r[i];
        c.eflags = fl;
        cpu386_run(&c, 100);
        /* the 8086, with both prefixes */
        emu86_reset(&a, m16, &h16, 0);
        for(int i = 0; i < 4; i++) a.sr[i] = 0;
        a.ip = 0x1000;
        m16[0x1000] = 0x67; m16[0x1001] = 0x66;
        memcpy(m16 + 0x1002, code, (size_t)n);
        for(int i = 0; i < 8; i++){ a.r[i] = (uint16_t)r[i]; a.rh[i] = (uint16_t)(r[i] >> 16); }
        a.flags = (uint16_t)fl;
        int res = emu86_run(&a, 100), ok = res == EMU_HALT;
        if(!ok) faults++;
        for(int i = 0; i < 8; i++) if((a.r[i] | (uint32_t)a.rh[i] << 16) != c.r[i]) ok = 0;
        if((a.flags ^ c.eflags) & fm) ok = 0;
        memcpy(m16 + 0x1000, m32 + 0x1000, 32);     /* the code differs by the prefixes */
        if(memcmp(m16 + 0x2000, m32 + 0x2000, 0xE000)){ ok = 0; memcpy(m16, m32, 0x10000); }
        if(!ok && bad++ < 12){
            printf("  FAIL"); for(int i = 0; i < n; i++) printf(" %02x", code[i]);
            printf("  res %d %s flags %04x/%04x fm %x\n", res, a.fault_why ? a.fault_why : "", a.flags, (unsigned)c.eflags & 0xFFFF, (unsigned)fm);
            for(int i = 0; i < 8; i++) if((a.r[i] | (uint32_t)a.rh[i] << 16) != c.r[i]) printf("       r%d in %08x got %08x want %08x\n", i, r[i], a.r[i] | (unsigned)a.rh[i] << 16, c.r[i]);
        }
    }
    int all = 1; for(int i = 0; i < 24; i++) if(kinds[i] < 1000) all = 0;
    printf("  %d random 32-bit instructions, 24 kinds; %d differ, %d stopped\n", N, bad, faults);
    printf("%d/%d passed\n", (bad == 0) + (faults == 0) + all, 3);
    return bad || faults || !all;
}
