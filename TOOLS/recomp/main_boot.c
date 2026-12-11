/* main_boot.c — muat pustaka + satu program (launcher/gow1/gow2), jalankan module_start pustaka, lalu program.
   Program dipilih dari argv[1] (nama image, mis. "gow1.elf"; diisi sceAppMgrLoadExec lewat rt_exec_program)
   atau $GOW_PROGRAM; tanpa keduanya: launcher (eboot.elf), seperti di Vita. */
#include "recomp_funcs.h"
#include "recomp_modules.h"
#include "hle/guest_heap.h"
#ifdef __SWITCH__
#include <switch.h>
void switch_setup(void);
void switch_hard_exit(int code);
void switch_set_next_program(const char *image);
const char *switch_next_program(void);
const char *switch_boot_menu(void);   /* switch_menu.c: NULL = pengguna keluar */
int switch_config(const char *key);
#else
#include <unistd.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
int rt_load_image_checked(const char *path, uint32_t expect_vaddr);
void hle_init_vars(void);
int compat_gxm_init(void);
void hle_thread_attach_main(CPU *c);

uint32_t g_process_param;
int rt_program_id = -1;   /* 0 launcher, 1 gow1, 2 gow2 (field prog recomp_modules) */
static const char *self_path;

/* indeks modul program untuk image "name" (tanpa folder, tanpa membedakan huruf besar; .self/.bin dianggap .elf) */
static int find_program(const char *name) {
    const char *b = strrchr(name, '/'); b = b ? b + 1 : name;
    const char *col = strrchr(b, ':'); if (col) b = col + 1;
    char want[64]; snprintf(want, sizeof want, "%s", b);
    char *dot = strrchr(want, '.'); if (dot) *dot = 0;
    for (unsigned i = 0; i < recomp_module_count; i++) {
        if (recomp_modules[i].prog < 0) continue;
        char have[64]; snprintf(have, sizeof have, "%s", recomp_modules[i].image);
        char *d = strrchr(have, '.'); if (d) *d = 0;
        if (!strcasecmp(have, want)) return (int)i;
    }
    return -1;
}

/* keluar proses dari game (exit, sceKernelExitProcess, LoadExec) */
void rt_hard_exit(int code) {
    fflush(NULL);
#ifdef __SWITCH__
    switch_hard_exit(code);
#endif
    _exit(code);
}

/* sceAppMgrLoadExec: proses diganti program lain.
   Switch: memuat ulang NRO lewat hbloader tidak aman (thread proses lama masih jalan), jadi pilihan disimpan ke
   program_berikutnya.txt lalu aplikasi ditutup; saat dibuka lagi program itu langsung dijalankan.
   Host: exec ulang biner ini. Mengembalikan <0 bila tidak bisa (program tidak ada). */
int rt_exec_program(const char *path) {
    int i = find_program(path);
    if (i < 0) { fprintf(stderr, "[exec] program tidak dikenal: %s\n", path); return -1; }
    fprintf(stderr, "[exec] pindah ke %s\n", recomp_modules[i].image);
#ifdef __SWITCH__
    switch_set_next_program(recomp_modules[i].image);
    fprintf(stderr, "[exec] aplikasi ditutup; buka lagi untuk masuk ke %s\n", recomp_modules[i].image);
    rt_hard_exit(0);
    return -2;
#else
    fflush(stderr);
    if (!self_path) return -2;
    execl("/proc/self/exe", self_path, recomp_modules[i].image, (char *)NULL);
    perror("execl");
    return -2;
#endif
}

int main(int argc, char **argv) {
    self_path = argc > 0 ? argv[0] : NULL;
#ifdef __SWITCH__
    switch_setup();
#endif
    const char *want = argc > 1 ? argv[1] : getenv("GOW_PROGRAM");
#ifdef __SWITCH__
    if (!want) want = switch_next_program();   /* pilihan launcher dari sesi sebelumnya */
    if (!want && switch_config("menu_awal")) {   /* pilih game langsung: tanpa tutup-buka ulang lewat launcher */
        want = switch_boot_menu();
        if (!want) rt_hard_exit(0);
    }
#endif
    int prog = want ? find_program(want) : find_program("eboot.elf");
    if (prog < 0) { fprintf(stderr, "program '%s' tidak ada\n", want ? want : "eboot.elf"); return 1; }
    g_process_param = recomp_modules[prog].process_param;
    rt_program_id = recomp_modules[prog].prog;
    fprintf(stderr, "[boot] program %s\n", recomp_modules[prog].image);
    /* modul terdekripsi (eboot.elf, gow1.elf, gow2.elf, libc.elf, libfios2.elf) satu folder dengan aset game (app0:):
       $SENRAN_VITADUMP, default $SENRAN_GAME_ROOT, default "PCSA00126" */
    const char *vd = getenv("SENRAN_VITADUMP"); if (!vd) vd = getenv("SENRAN_GAME_ROOT"); if (!vd) vd = "PCSA00126";
    for (unsigned i = 0; i < recomp_module_count; i++) {
        if (recomp_modules[i].prog >= 0 && (int)i != prog) continue;
        char p[1024]; snprintf(p, sizeof p, "%s/%s", vd, recomp_modules[i].image);
        if (rt_load_image_checked(p, recomp_modules[i].seg0_vaddr)) {
            /* dump asli menaruh pustaka di sce_module/ */
            snprintf(p, sizeof p, "%s/sce_module/%s", vd, recomp_modules[i].image);
            if (rt_load_image_checked(p, recomp_modules[i].seg0_vaddr)) { fprintf(stderr, "gagal muat %s\n", recomp_modules[i].image); return 1; }
        }
    }
    hle_init_vars();
    if (!getenv("SENRAN_NO_GXM") && compat_gxm_init()) { fprintf(stderr, "GXM init gagal\n"); return 2; }
    static CPU c;
    hle_thread_attach_main(&c);
    for (unsigned i = 0; i < recomp_module_count; i++) {
        if (!recomp_modules[i].start) continue;
        if (recomp_modules[i].prog >= 0 && (int)i != prog) continue;
        memset(c.r, 0, sizeof c.r);
        c.r[13] = GUEST_STACK_END; c.r[14] = 0xDEAD0001u;
        fprintf(stderr, "[boot] module_start %s\n", recomp_modules[i].name);
        recomp_modules[i].start(&c);
        fprintf(stderr, "[boot] module_start %s -> %08X\n", recomp_modules[i].name, c.r[0]);
    }
    rt_hard_exit(0);   /* Switch: jangan kembali ke hbloader dengan thread lain masih jalan */
    return 0;
}
