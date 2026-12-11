/* switch_menu.c — menu awal bergambar: pilih God of War / God of War II langsung, tanpa lewat launcher Vita.
   Launcher Vita (eboot) berpindah game lewat sceAppMgrLoadExec, yang di Switch berarti aplikasi ditutup lalu dibuka
   lagi (thread, GPU, dan layanan launcher tidak bisa dibongkar di tengah jalan). Menu ini berjalan sebelum kode guest,
   GPU, dan audio, jadi game yang dipilih langsung dimuat dalam proses yang sama: satu NRO, sekali jalan.
   Game sendiri tidak pernah kembali ke launcher (gow1/gow2 tidak mengimpor sceAppMgrLoadExec).
   Tampilan utama meniru launcher asli memakai gambar launcher dari dump pengguna (System.psarc, lihat menu_assets.c):
   latar, logo God of War / God of War II, Credits (kredit dibaca dari eboot.elf). Bila gambar itu tidak ada dipakai
   tampilan pengganti (latar pic0.png, sampul opsional sampul/gow1.png dan gow2.png, plus tombol launcher Vita).
   Tidak ada gambar yang dibawa NRO.
   Digambar CPU (menu_draw.c) ke framebuffer libnx, lalu framebuffer dilepas sebelum Vulkan memakai jendela. */
#include <switch.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menu_draw.h"
#include "menu_assets.h"
#include <math.h>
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

static void present_black(Framebuffer *fb) {
    for (int i = 0; i < 2; i++) {
        u32 stride = 0;
        u32 *px = (u32 *)framebufferBegin(fb, &stride);
        for (int y = 0; y < MENU_H; y++) memset(px + y * (stride / 4), 0, MENU_W * 4);
        framebufferEnd(fb);
    }
}

/* tampilan launcher asli (gambar dari dump). Mengembalikan pilihan 0/1, -1 = keluar, -2 = tidak tersedia */
static int original_menu(Framebuffer *fb, PadState *pad) {
    MenuOriginal o;
    if (menu_load_original(BASE "/PCSA00126", "US", &o) < 4) {
        for (int i = 0; i < ORIG_COUNT; i++) free(o.img[i].px);
        return -2;
    }
    MenuOriginalLayout l;
    const int ok = menu_original_prepare(&l, o.img);
    for (int i = 0; i < ORIG_COUNT; i++) free(o.img[i].px);
    if (!ok) { menu_original_free(&l); return -2; }
    MenuCreditLine *lines = NULL; char *store = NULL;
    const int nlines = menu_load_credits(BASE "/PCSA00126", &lines, &store);
    const float credits_h = nlines ? menu_credits_height(lines, nlines) : 0;
    int sel = read_last(), chosen = -1, credits = 0;
    if (sel > 1) sel = 0;
    float fade = 0, scroll = 0; unsigned tick = 0;
    while (appletMainLoop()) {
        padUpdate(pad);
        const u64 k = padGetButtonsDown(pad);
        if (credits) {
            scroll += 1.0f + ((padGetButtons(pad) & HidNpadButton_AnyDown) ? 6.0f : 0.0f);
            if ((k & (HidNpadButton_B | HidNpadButton_A | HidNpadButton_Plus)) || scroll > credits_h + MENU_H) credits = 0;
        } else {
            if (k & HidNpadButton_AnyLeft) sel = sel == 1 ? 0 : sel;
            if (k & HidNpadButton_AnyRight) sel = sel == 0 ? 1 : sel;
            if (k & HidNpadButton_AnyDown) sel = 2;
            if (k & HidNpadButton_AnyUp) sel = sel == 2 ? 0 : sel;
            if (k & HidNpadButton_A) {
                if (sel < 2) { chosen = sel; break; }
                if (nlines) { credits = 1; scroll = 0; }
            }
            if (k & HidNpadButton_Plus) break;
        }
        if (fade < 1.0f) { fade += (1.0f - fade) * 0.12f; if (fade > 0.995f) fade = 1.0f; }
        const float pulse = 0.5f + 0.5f * sinf(tick++ * 0.08f);
        u32 stride = 0;
        u32 *px = (u32 *)framebufferBegin(fb, &stride);
        if (credits) menu_draw_credits(&l, lines, nlines, scroll, px, (int)(stride / 4));
        else menu_draw_original(&l, sel, pulse, fade, px, (int)(stride / 4));
        framebufferEnd(fb);   /* menunggu vsync */
    }
    menu_original_free(&l);
    free(lines); free(store);
    return chosen;
}

/* tampilan pengganti bila gambar launcher asli tidak ada. Mengembalikan pilihan 0..2, -1 = keluar */
static int fallback_menu(Framebuffer *fb, PadState *pad) {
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
    if (!ready) { menu_free(&m); return read_last(); }
    int sel = read_last(), chosen = -1, dirty = 2;
    while (appletMainLoop()) {
        padUpdate(pad);
        const u64 k = padGetButtonsDown(pad);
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
            u32 *px = (u32 *)framebufferBegin(fb, &stride);
            menu_draw(&m, sel, px, (int)(stride / 4), NULL);
            framebufferEnd(fb);
            dirty--;
        } else svcSleepThread(16000000);
    }
    menu_free(&m);
    return chosen;
}

/* mengembalikan nama image program, atau NULL bila pengguna keluar */
const char *switch_boot_menu(void) {
    switch_menu_active = 1;
    Framebuffer fb;
    if (R_FAILED(framebufferCreate(&fb, nwindowGetDefault(), MENU_W, MENU_H, PIXEL_FORMAT_RGBA_8888, 2))) {
        fprintf(stderr, "[menu] tidak bisa membuat tampilan; memakai pilihan terakhir\n");
        switch_menu_active = 0;
        return image_name[read_last()];
    }
    framebufferMakeLinear(&fb);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad; padInitializeDefault(&pad);
    int chosen = original_menu(&fb, &pad);
    if (chosen == -2) { fprintf(stderr, "[menu] gambar launcher asli tidak lengkap; memakai tampilan pengganti\n"); chosen = fallback_menu(&fb, &pad); }
    else fprintf(stderr, "[menu] tampilan launcher asli\n");
    present_black(&fb);   /* layar hitam sebelum diserahkan ke renderer game */
    framebufferClose(&fb);
    switch_menu_active = 0;
    if (chosen < 0) return NULL;
    FILE *f = fopen(LAST_FILE, "w");
    if (f) { fprintf(f, "%s\n", image_name[chosen]); fclose(f); }
    fprintf(stderr, "[menu] dipilih: %s\n", item_label[chosen]);
    return image_name[chosen];
}
