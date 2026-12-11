/* switch_menu.c — menu awal: pilih God of War / God of War II langsung, tanpa lewat launcher Vita.
   Launcher Vita (eboot) berpindah game lewat sceAppMgrLoadExec, yang di Switch berarti aplikasi ditutup lalu dibuka
   lagi (thread, GPU, dan layanan launcher tidak bisa dibongkar di tengah jalan). Dengan menu ini program dipilih
   sebelum kode guest, GPU, dan audio berjalan, jadi game langsung terbuka dalam satu kali jalan.
   Game sendiri tidak pernah kembali ke launcher (gow1/gow2 tidak mengimpor sceAppMgrLoadExec).
   Tampil memakai konsol teks libnx; framebuffer dilepas lagi (consoleExit) sebelum Vulkan memakai jendela. */
#include <switch.h>
#include <stdio.h>
#include <string.h>
#include <sys/iosupport.h>

#define BASE "sdmc:/switch/GodofWar-Switch"
#define LAST_FILE BASE "/pilihan_menu.txt"
extern volatile int switch_menu_active;   /* switch_setup.c: penjaga macet diam selama menu */

static const struct { const char *label, *image; } item[] = {
    { "God of War", "gow1.elf" },
    { "God of War II", "gow2.elf" },
    { "Menu koleksi asli (launcher Vita)", "eboot.elf" },
};
#define ITEMS (int)(sizeof item / sizeof item[0])

static int read_last(void) {
    char buf[64] = { 0 };
    FILE *f = fopen(LAST_FILE, "r");
    if (!f) return 0;
    if (!fgets(buf, sizeof buf, f)) buf[0] = 0;
    fclose(f);
    buf[strcspn(buf, "\r\n ")] = 0;
    for (int i = 0; i < ITEMS; i++) if (!strcmp(buf, item[i].image)) return i;
    return 0;
}

static void draw(int sel) {
    printf("\x1b[2J\x1b[1;1H");
    printf("\n  God of War: Collection\n\n");
    for (int i = 0; i < ITEMS; i++) printf("  %s %s\n\n", i == sel ? ">" : " ", item[i].label);
    printf("\n  Atas/Bawah = pilih   A = mulai   + = keluar\n");
    printf("  Saat film (cutscene) berjalan: tombol - = lewati film\n");
    printf("  Menu ini bisa dimatikan di config.ini (menu_awal=false)\n");
    consoleUpdate(NULL);
}

/* mengembalikan nama image program, atau NULL bila pengguna keluar */
const char *switch_boot_menu(void) {
    switch_menu_active = 1;
    /* consoleInit mengganti perangkat stdout/stderr; dikembalikan setelah consoleExit agar printf berikutnya
       tidak menulis ke konsol yang sudah ditutup */
    const devoptab_t *saved_out = devoptab_list[STD_OUT], *saved_err = devoptab_list[STD_ERR];
    consoleInit(NULL);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad; padInitializeDefault(&pad);
    int sel = read_last(), chosen = -1;
    draw(sel);
    while (appletMainLoop()) {
        padUpdate(&pad);
        const u64 k = padGetButtonsDown(&pad);
        if (k & (HidNpadButton_AnyUp)) { sel = (sel + ITEMS - 1) % ITEMS; draw(sel); }
        if (k & (HidNpadButton_AnyDown)) { sel = (sel + 1) % ITEMS; draw(sel); }
        if (k & HidNpadButton_A) { chosen = sel; break; }
        if (k & HidNpadButton_Plus) break;
        svcSleepThread(16000000);
    }
    printf("\x1b[2J"); consoleUpdate(NULL);
    consoleExit(NULL);
    devoptab_list[STD_OUT] = saved_out; devoptab_list[STD_ERR] = saved_err;
    switch_menu_active = 0;
    if (chosen < 0) return NULL;
    FILE *f = fopen(LAST_FILE, "w");
    if (f) { fprintf(f, "%s\n", item[chosen].image); fclose(f); }
    fprintf(stderr, "[menu] dipilih: %s\n", item[chosen].label);
    return item[chosen].image;
}
