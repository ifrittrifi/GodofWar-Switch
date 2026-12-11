/* rt_host.c — runtime uji di host Linux: memuat image guest, dispatch tak langsung, laporan UNIMPL/HLE. */
#include "recomp_funcs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hle/guest_heap.h"
#ifdef __SWITCH__
#include <malloc.h>
#else
#include <sys/mman.h>
#include <execinfo.h>
#endif

uint8_t *MEM;

/* Tembolok target panggilan tak langsung. recomp_table berisi puluhan ribu fungsi: pencarian biner tiap
   panggilan virtual memakan ~12% sampel FrameStepLoop di profil. Isinya hanya indeks tabel dan selalu
   dicocokkan lagi dengan alamatnya, jadi aman dipakai bersama antar-thread tanpa kunci: isi yang basi atau
   direbut target lain hanya membuat pencarian biner diulang, tidak bisa salah memanggil fungsi. */
#define ICALL_BITS 14
static uint32_t icall_cache[1u << ICALL_BITS];

void call_indirect(CPU *c, uint32_t target) {
    uint32_t a = target & ~1u;
    uint32_t *slot = &icall_cache[((a >> 1) ^ (a >> (1 + ICALL_BITS))) & ((1u << ICALL_BITS) - 1)];
    unsigned hit = __atomic_load_n(slot, __ATOMIC_RELAXED);
    if (__builtin_expect(hit < recomp_table_count && recomp_table[hit].addr == a, 1)) { recomp_table[hit].fn(c); return; }
    unsigned lo = 0, hi = recomp_table_count;
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        if (recomp_table[mid].addr < a) lo = mid + 1; else hi = mid;
    }
    if (lo < recomp_table_count && recomp_table[lo].addr == a) {
        __atomic_store_n(slot, lo, __ATOMIC_RELAXED);
        recomp_table[lo].fn(c);
        return;
    }
    fprintf(stderr, "call_indirect: target 0x%08X bukan awal fungsi\n", target);
    fprintf(stderr, "  r0=%08X r1=%08X r2=%08X r3=%08X sp=%08X lr=%08X\n", c->r[0], c->r[1], c->r[2], c->r[3], c->r[13], c->r[14]);
#ifdef __SWITCH__
    { void switch_log_backtrace(void); switch_log_backtrace(); }
#else
    fputs("  jejak panggilan host (f_XXXXXXXX = fungsi guest):\n", stderr);
    void *bt[64]; int n = backtrace(bt, 64); fflush(stderr); backtrace_symbols_fd(bt, n, 2);
#endif
    abort();
}
void recomp_unimpl(CPU *c, uint32_t addr) { (void)c; fprintf(stderr, "UNIMPL @0x%08X\n", addr); abort(); }
void recomp_trap(CPU *c, uint32_t addr) { (void)c; fprintf(stderr, "TRAP (bkpt/udf) @0x%08X\n", addr); abort(); }
void recomp_noreturn(CPU *c, uint32_t addr) { (void)c; fprintf(stderr, "NORETURN setelah 0x%08X\n", addr); exit(3); }
void hle_missing(CPU *c, const char *lib, const char *name, uint32_t nid) {
    /* tahap porting: catat tiap fungsi sekali, kembalikan 0, dan lanjut */
    static uint32_t seen[256]; static unsigned ns;
    c->r[0] = 0;
    for (unsigned i = 0; i < ns && i < 256; i++) if (seen[i] == nid) return;
    if (ns < 256) seen[ns++] = nid;
    fprintf(stderr, "HLE belum ada: %s %s (0x%08X)\n", lib, name, nid);
}

/* relokasi PT_SCE_RELA (format 0 panjang / 1 pendek), sama dengan TOOLS/vita_elf_prep.py: dipakai saat modul
   dimuat di alamat lain dari vaddr di berkasnya (semua dump PCSA00126 berbasis 0x81000000, lihat recompile.sh). */
static void movw_arm(uint32_t a, uint32_t v) { uint32_t i = LD32(a); ST32(a, (i & 0xFFF0F000u) | ((v & 0xF000u) << 4) | (v & 0x0FFFu)); }
static void movw_thm(uint32_t a, uint32_t v) {
    uint32_t hi = LD16(a), lo = LD16(a + 2);
    hi = (hi & 0xFBF0u) | (((v >> 11) & 1u) << 10) | ((v >> 12) & 0xFu);
    lo = (lo & 0x8F00u) | (((v >> 8) & 7u) << 12) | (v & 0xFFu);
    ST16(a, hi); ST16(a + 2, lo);
}
static void reloc_apply(unsigned code, uint32_t P, uint32_t V) {
    switch (code) {
    case 2: case 38: ST32(P, V); break;            /* ABS32, TARGET1 */
    case 3: ST32(P, V - P); break;                 /* REL32 */
    case 43: movw_arm(P, V & 0xFFFFu); break;      /* MOVW_ABS_NC */
    case 44: movw_arm(P, V >> 16); break;          /* MOVT_ABS */
    case 47: movw_thm(P, V & 0xFFFFu); break;      /* THM_MOVW_ABS_NC */
    case 48: movw_thm(P, V >> 16); break;          /* THM_MOVT_ABS */
    default: break;                                /* tipe lain tidak muncul di dump PCSA00126 (stats.txt) */
    }
}
static void reloc_segment(const uint8_t *d, uint32_t n, const uint32_t *segva, int nseg) {
    uint32_t o = 0;
    while (o + 8 <= n) {
        uint32_t w0; memcpy(&w0, d + o, 4);
        unsigned fmt = w0 & 0xF, symseg = (w0 >> 4) & 0xF, code = (w0 >> 8) & 0xFF, datseg = (w0 >> 16) & 0xF;
        uint32_t S = (int)symseg < nseg ? segva[symseg] : 0, D = (int)datseg < nseg ? segva[datseg] : 0;
        if (fmt == 1) {
            uint32_t w1; memcpy(&w1, d + o + 4, 4);
            uint32_t off = ((w0 >> 20) & 0xFFFu) | ((w1 & 0x3FFu) << 12);
            reloc_apply(code, D + off, S + (w1 >> 10));
            o += 8;
        } else if (fmt == 0) {
            if (o + 12 > n) break;
            uint32_t add, off; memcpy(&add, d + o + 4, 4); memcpy(&off, d + o + 8, 4);
            unsigned code2 = (w0 >> 20) & 0xFF, dist2 = (w0 >> 28) & 0xF;
            reloc_apply(code, D + off, S + add);
            if (code2) reloc_apply(code2, D + off + dist2 * 2, S + add);
            o += 12;
        } else {
            fprintf(stderr, "relokasi format %u belum didukung\n", fmt);
            return;
        }
    }
}

/* memuat ELF modul Vita (dump terdekripsi) atau linked.elf (section) ke MEM.
   expect_vaddr: vaddr segmen pertama yang dipakai saat rekompilasi (0 = pakai vaddr berkas). Bila berbeda dari
   vaddr di berkas, semua segmen digeser sama jauh lalu relokasi PT_SCE_RELA diterapkan ulang. */
int rt_load_image_checked(const char *path, uint32_t expect_vaddr) {
    if (!MEM) {
#ifdef __SWITCH__
        /* tanpa reservasi 4 GB: alamat guest di luar jendela ini (termasuk NULL) membuat proses crash */
        const size_t size = GUEST_STACK_END - GUEST_WINDOW_BASE;
        uint8_t *block = memalign(0x1000, size);
        if (!block) { fprintf(stderr, "memori guest %zu MB gagal dialokasi (jalankan lewat title takeover)\n", size >> 20); return -1; }
        memset(block, 0, size);
        MEM = (uint8_t *)((uintptr_t)block - GUEST_WINDOW_BASE);
#else
        MEM = mmap(NULL, 1ull << 32, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
        if (MEM == MAP_FAILED) { MEM = NULL; return -1; }
        /* seperti di Switch: alamat guest di luar jendela modul/heap/stack tidak boleh diakses (di Switch itu memori host) */
        mprotect(MEM, GUEST_WINDOW_LOW, PROT_NONE);
        mprotect(MEM + GUEST_STACK_END, (1ull << 32) - GUEST_STACK_END, PROT_NONE);
#endif
    }
    FILE *f = fopen(path, "rb"); if (!f) { fprintf(stderr, "tidak bisa membuka %s\n", path); return -1; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc(n); if (fread(b, 1, n, f) != (size_t)n) { fclose(f); free(b); return -1; } fclose(f);
    if (memcmp(b, "\x7f" "ELF", 4)) { fprintf(stderr, "%s bukan ELF (masih terenkripsi?)\n", path); free(b); return -1; }
    uint32_t phoff, shoff; uint16_t phnum, shnum;
    memcpy(&phoff, b + 28, 4); memcpy(&shoff, b + 32, 4); memcpy(&phnum, b + 44, 2); memcpy(&shnum, b + 48, 2);
    if (phnum) {
        uint32_t segva[8]; int nseg = 0; uint32_t delta = 0;
        for (int i = 0; i < phnum; i++) {
            uint32_t p[8]; memcpy(p, b + phoff + 32 * i, 32);
            if (p[0] != 1) continue;                       /* PT_LOAD */
            if (nseg == 0 && expect_vaddr) delta = expect_vaddr - p[2];
            uint32_t va = p[2] + delta;
            if (va < GUEST_WINDOW_LOW || (uint64_t)va + p[5] > GUEST_HEAP_BASE) {
                fprintf(stderr, "%s: segmen 0x%08X+0x%X di luar area modul\n", path, va, p[5]); free(b); return -1;
            }
            memcpy(MEM + va, b + p[1], p[4]);
            memset(MEM + va + p[4], 0, p[5] - p[4]);
            if (nseg < 8) segva[nseg++] = va;
        }
        if (delta) {
            for (int i = 0; i < phnum; i++) {
                uint32_t p[8]; memcpy(p, b + phoff + 32 * i, 32);
                if (p[0] == 0x60000000u) reloc_segment(b + p[1], p[4], segva, nseg);   /* PT_SCE_RELA */
            }
            fprintf(stderr, "[muat] %s -> 0x%08X (dipindah 0x%08X)\n", path, segva[0], delta);
        }
    } else {
        for (int i = 0; i < shnum; i++) {
            uint32_t s[10]; memcpy(s, b + shoff + 40 * i, 40);
            if (s[1] == 1) memcpy(MEM + s[3], b + s[4], s[5]);
        }
    }
    free(b);
    return 0;
}
int rt_load_image(const char *path) { return rt_load_image_checked(path, 0); }
