/* menu_draw.h — gambar menu awal ke buffer 1280x720 (RGBA8888, u32 = R | G<<8 | B<<16 | A<<24).
   Tanpa libnx agar bisa dicoba di PC (TOOLS/menu/preview.c menulis PNG). */
#pragma once
#include <stdint.h>

#define MENU_W 1280
#define MENU_H 720
#define MENU_ITEMS 3   /* 0 = God of War, 1 = God of War II, 2 = launcher Vita */

typedef struct { uint32_t *px; int w, h; } MenuImage;   /* gambar sumber, sudah RGBA */

typedef struct {
    MenuImage background;   /* opsional (sce_sys/pic0.png dari dump pengguna) */
    MenuImage cover[2];     /* opsional (sampul/gow1.*, sampul/gow2.*) */
    uint32_t *bg_cache;     /* latar yang sudah diskalakan + digelapkan (dibuat menu_prepare) */
    uint32_t *card_cache[2];
    float anim[MENU_ITEMS]; /* 0..1, bergerak menuju item terpilih */
    float fade;             /* 0..1 saat muncul */
} MenuState;

int menu_prepare(MenuState *m);   /* 0 = gagal alokasi */
void menu_free(MenuState *m);
/* langkah animasi; mengembalikan 1 bila masih bergerak (perlu digambar lagi) */
int menu_step(MenuState *m, int sel);
void menu_draw(const MenuState *m, int sel, uint32_t *dst, int stride, const char *message);

/* ---- tampilan launcher asli (gambar dari dump pengguna, lihat menu_assets.c) */
typedef struct {
    MenuImage scaled[6];   /* urutan ORIG_* (menu_assets.h), sudah diskalakan ke layar 1280x720 */
    int x[6], y[6];        /* posisi kiri-atas ikon di layar 1280x720 */
    MenuImage indicator[3];/* penanda pilihan yang sudah direntang untuk tiap ikon (GOW1, GOW2, Credits) */
} MenuOriginalLayout;
/* membangun tata letak dari gambar asli (MenuImage[6] urutan ORIG_*); 0 bila gambar inti tidak lengkap */
int menu_original_prepare(MenuOriginalLayout *l, const MenuImage *img);
void menu_original_free(MenuOriginalLayout *l);
void menu_draw_original(const MenuOriginalLayout *l, int sel, float pulse, float fade, uint32_t *dst, int stride);

/* ---- kredit: baris teks dengan ukuran dan jarak setelahnya (dari tabel eboot.elf) */
typedef struct { const char *text; float scale, gap; } MenuCreditLine;
void menu_draw_credits(const MenuOriginalLayout *l, const MenuCreditLine *lines, int count, float scroll, uint32_t *dst, int stride);
float menu_credits_height(const MenuCreditLine *lines, int count);
