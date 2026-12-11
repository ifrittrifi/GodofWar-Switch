/* switch_menu.c — menu awal bergambar: pilih God of War / God of War II langsung, tanpa lewat launcher Vita.
   Launcher Vita (eboot) berpindah game lewat sceAppMgrLoadExec, yang di Switch berarti aplikasi ditutup lalu dibuka
   lagi (thread, GPU, dan layanan launcher tidak bisa dibongkar di tengah jalan). Menu ini berjalan sebelum kode guest,
   GPU, dan audio, jadi game yang dipilih langsung dimuat dalam proses yang sama: satu NRO, sekali jalan.
   Game sendiri tidak pernah kembali ke launcher (gow1/gow2 tidak mengimpor sceAppMgrLoadExec).
   Gambar (tidak dibawa NRO, dibaca dari kartu SD bila ada):
     latar  PCSA00126/sce_sys/pic0.png (dari dump pengguna; bila tidak ada: latar bawaan)
     sampul sampul/gow1.(png|jpg) dan sampul/gow2.(png|jpg) (opsional, dari pengguna)
   Digambar CPU (menu_draw.c) ke framebuffer libnx, lalu framebuffer dilepas sebelum Vulkan memakai jendela. */
#include <switch.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menu_draw.h"
#include "stb_image.h"   /* implementasi ada di renderer (texture/replacement.cpp) */

#define BASE "sdmc:/switch/GodofWar-Switch"
#define LAST_FILE BASE "/pilihan_menu.txt"
extern volatile int switch_menu_active;   /* switch_setup.c: penjaga macet diam selama menu */

static const char *const image_name[MENU_ITEMS] = { "gow1.elf", "gow2.elf", "eboot.elf" };
static const char *const item_label[MENU_ITEMS] = { "God of War", "God of War II", "launcher Vita" };

static int read_last(void) {
    char buf[64] = { 0 };
    FILE *f = fopen(LAST_FILE, "r");
    if (!f) return 0;
    if (!fgets(buf, sizeof buf, f)) buf[0] = 0;
    fclose(f);
    buf[strcspn(buf, "\r\n ")] = 0;
    for (int i = 0; i < MENU_ITEMS; i++) if (!strcmp(buf, image_name[i])) return i;
    return 0;
}

static MenuImage load_image(const char *const *paths) {
    MenuImage im = { 0 };
    for (; *paths; paths++) {
        int n = 0;
        im.px = (uint32_t *)stbi_load(*paths, &im.w, &im.h, &n, 4);
        if (im.px) { fprintf(stderr, "[menu] gambar %s (%dx%d)\n", *paths, im.w, im.h); return im; }
    }
    return im;
}

/* mengembalikan nama image program, atau NULL bila pengguna keluar */
const char *switch_boot_menu(void) {
    switch_menu_active = 1;
    static const char *const bg_paths[] = { BASE "/PCSA00126/sce_sys/pic0.png", BASE "/PCSA00126/sce_sys/livearea/contents/bg.png", NULL };
    static const char *const c1[] = { BASE "/sampul/gow1.png", BASE "/sampul/gow1.jpg", BASE "/sampul/gow1.jpeg", NULL };
    static const char *const c2[] = { BASE "/sampul/gow2.png", BASE "/sampul/gow2.jpg", BASE "/sampul/gow2.jpeg", NULL };
    MenuState m = { 0 };
    m.background = load_image(bg_paths);
    m.cover[0] = load_image(c1);
    m.cover[1] = load_image(c2);
    const int ready = menu_prepare(&m);
    /* gambar sumber tidak diperlukan lagi setelah diskalakan; menu_draw hanya memeriksa cover[i].px != NULL */
    stbi_image_free(m.background.px); m.background.px = NULL;
    for (int i = 0; i < 2; i++) if (m.cover[i].px) { stbi_image_free(m.cover[i].px); m.cover[i].px = (uint32_t *)&m; }

    int chosen = -1;
    Framebuffer fb;
    if (!ready || R_FAILED(framebufferCreate(&fb, nwindowGetDefault(), MENU_W, MENU_H, PIXEL_FORMAT_RGBA_8888, 2))) {
        fprintf(stderr, "[menu] tidak bisa membuat tampilan; memakai pilihan terakhir\n");
        menu_free(&m);
        switch_menu_active = 0;
        return image_name[read_last()];
    }
    framebufferMakeLinear(&fb);

    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad; padInitializeDefault(&pad);
    int sel = read_last(), dirty = 2;
    while (appletMainLoop()) {
        padUpdate(&pad);
        const u64 k = padGetButtonsDown(&pad);
        const int before = sel;
        if (k & HidNpadButton_AnyLeft) sel = sel == 1 ? 0 : sel;
        if (k & HidNpadButton_AnyRight) sel = sel == 0 ? 1 : sel;
        if (k & HidNpadButton_AnyDown) sel = 2;
        if (k & HidNpadButton_AnyUp) sel = sel == 2 ? 0 : sel;
        if (sel != before) dirty = 2;
        if (k & HidNpadButton_A) { chosen = sel; break; }
        if (k & HidNpadButton_Plus) break;
        if (menu_step(&m, sel)) dirty = 2;
        if (dirty) {   /* dua buffer: gambar ulang dua kali setelah berubah */
            u32 stride = 0;
            u32 *px = (u32 *)framebufferBegin(&fb, &stride);
            menu_draw(&m, sel, px, (int)(stride / 4), NULL);
            framebufferEnd(&fb);
            dirty--;
        } else svcSleepThread(16000000);
    }
    /* layar hitam sebelum diserahkan ke renderer game */
    for (int i = 0; i < 2; i++) {
        u32 stride = 0;
        u32 *px = (u32 *)framebufferBegin(&fb, &stride);
        for (int y = 0; y < MENU_H; y++) memset(px + y * (stride / 4), 0, MENU_W * 4);
        framebufferEnd(&fb);
    }
    framebufferClose(&fb);
    menu_free(&m);
    switch_menu_active = 0;
    if (chosen < 0) return NULL;
    FILE *f = fopen(LAST_FILE, "w");
    if (f) { fprintf(f, "%s\n", image_name[chosen]); fclose(f); }
    fprintf(stderr, "[menu] dipilih: %s\n", item_label[chosen]);
    return image_name[chosen];
}
