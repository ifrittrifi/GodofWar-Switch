/* menu_draw.c — tampilan menu awal: latar, dua kartu game, tombol launcher Vita, petunjuk tombol.
   Gambar sampul/latar tidak dibawa NRO: dibaca saat jalan dari dump/folder pengguna (lihat switch_menu.c). */
#include "menu_draw.h"
#include "menu_font.h"
#include <stdlib.h>
#include <string.h>

#define CARD_W 320
#define CARD_H 400
#define CARD_Y 175
#define CARD_GAP 60
#define LIFT 14
#define GOLD 0xD4AF37u   /* 0xRRGGBB */

static inline uint32_t rgb(uint32_t c) { return ((c >> 16) & 0xFF) | (c & 0xFF00) | ((c & 0xFF) << 16) | 0xFF000000u; }
static inline uint32_t blend(uint32_t d, uint32_t s, unsigned a) {   /* s dalam format piksel, a 0..255 */
    const unsigned ia = 255 - a;
    const uint32_t r = ((d & 0xFF) * ia + (s & 0xFF) * a) / 255, g = (((d >> 8) & 0xFF) * ia + ((s >> 8) & 0xFF) * a) / 255,
                   b = (((d >> 16) & 0xFF) * ia + ((s >> 16) & 0xFF) * a) / 255;
    return r | g << 8 | b << 16 | 0xFF000000u;
}
static inline uint32_t scale(uint32_t c, unsigned k) {   /* k 0..256 */
    return ((c & 0xFF) * k >> 8) | ((((c >> 8) & 0xFF) * k >> 8) << 8) | ((((c >> 16) & 0xFF) * k >> 8) << 16) | 0xFF000000u;
}

/* skala "cover": gambar memenuhi kotak w x h, kelebihan dipotong di tengah; bilinear */
static void cover_fit(const MenuImage *src, uint32_t *dst, int w, int h) {
    const float sx = (float)src->w / w, sy = (float)src->h / h, s = sx < sy ? sx : sy;
    const float ox = (src->w - w * s) * 0.5f, oy = (src->h - h * s) * 0.5f;
    for (int y = 0; y < h; y++) {
        float fy = oy + (y + 0.5f) * s - 0.5f; if (fy < 0) fy = 0;
        int y0 = (int)fy; if (y0 > src->h - 1) y0 = src->h - 1;
        const int y1 = y0 + 1 < src->h ? y0 + 1 : y0; const unsigned ty = (unsigned)((fy - y0) * 256);
        for (int x = 0; x < w; x++) {
            float fx = ox + (x + 0.5f) * s - 0.5f; if (fx < 0) fx = 0;
            int x0 = (int)fx; if (x0 > src->w - 1) x0 = src->w - 1;
            const int x1 = x0 + 1 < src->w ? x0 + 1 : x0; const unsigned tx = (unsigned)((fx - x0) * 256);
            const uint32_t a = src->px[y0 * src->w + x0], b = src->px[y0 * src->w + x1], c = src->px[y1 * src->w + x0], d = src->px[y1 * src->w + x1];
            uint32_t out = 0xFF000000u;
            for (int sh = 0; sh < 24; sh += 8) {
                const unsigned top = (((a >> sh) & 0xFF) * (256 - tx) + ((b >> sh) & 0xFF) * tx) >> 8;
                const unsigned bot = (((c >> sh) & 0xFF) * (256 - tx) + ((d >> sh) & 0xFF) * tx) >> 8;
                out |= ((top * (256 - ty) + bot * ty) >> 8) << sh;
            }
            dst[y * w + x] = out;
        }
    }
}

/* ---- teks */
static int text_width(const MenuFont *f, const char *s) {
    int w = 0;
    for (; *s; s++) { const unsigned c = (unsigned char)*s; if (c >= 32 && c < 127) w += f->g[c - 32].adv; }
    return w;
}
static void text(uint32_t *dst, int stride, const MenuFont *f, int x, int y, const char *s, uint32_t color, unsigned alpha) {
    const uint32_t col = rgb(color);
    for (; *s; s++) {
        const unsigned c = (unsigned char)*s;
        if (c < 32 || c >= 127) continue;
        const MenuGlyph *g = &f->g[c - 32];
        for (int gy = 0; gy < g->h; gy++) {
            const int py = y + g->y + gy; if (py < 0 || py >= MENU_H) continue;
            for (int gx = 0; gx < g->w; gx++) {
                const int px = x + g->x + gx; if (px < 0 || px >= MENU_W) continue;
                const unsigned a = f->px[g->off + gy * g->w + gx] * alpha / 255;
                if (a) dst[py * stride + px] = blend(dst[py * stride + px], col, a);
            }
        }
        x += g->adv;
    }
}
static void text_center(uint32_t *dst, int stride, const MenuFont *f, int cx, int y, const char *s, uint32_t color, unsigned alpha) {
    text(dst, stride, f, cx - text_width(f, s) / 2, y, s, color, alpha);
}

/* ---- bentuk */
static void rect(uint32_t *dst, int stride, int x, int y, int w, int h, uint32_t color, unsigned alpha) {
    const uint32_t col = rgb(color);
    for (int j = y < 0 ? 0 : y; j < y + h && j < MENU_H; j++)
        for (int i = x < 0 ? 0 : x; i < x + w && i < MENU_W; i++) dst[j * stride + i] = blend(dst[j * stride + i], col, alpha);
}
static void frame(uint32_t *dst, int stride, int x, int y, int w, int h, int t, uint32_t color, unsigned alpha) {
    rect(dst, stride, x - t, y - t, w + 2 * t, t, color, alpha);
    rect(dst, stride, x - t, y + h, w + 2 * t, t, color, alpha);
    rect(dst, stride, x - t, y, t, h, color, alpha);
    rect(dst, stride, x + w, y, t, h, color, alpha);
}

/* ---- latar dan kartu bawaan (tanpa gambar pengguna) */
static void default_background(uint32_t *bg) {
    for (int y = 0; y < MENU_H; y++)
        for (int x = 0; x < MENU_W; x++) {
            const float fy = (float)y / MENU_H, dx = (x - MENU_W * 0.5f) / (MENU_W * 0.5f), dy = (y - MENU_H * 0.45f) / (MENU_H * 0.6f);
            float v = 1.0f - 0.55f * (dx * dx + dy * dy); if (v < 0) v = 0;
            const unsigned r = (unsigned)(18 + 70 * v * (1.0f - 0.5f * fy)), g = (unsigned)(6 + 10 * v), b = (unsigned)(6 + 8 * v);
            bg[y * MENU_W + x] = r | g << 8 | b << 16 | 0xFF000000u;
        }
}
static void default_card(uint32_t *card, int which) {
    for (int y = 0; y < CARD_H; y++)
        for (int x = 0; x < CARD_W; x++) {
            const float fy = (float)y / CARD_H;
            /* God of War: merah tua; God of War II: perunggu gelap */
            const unsigned r = (unsigned)((which ? 70 : 92) * (1.0f - 0.65f * fy)) + 8, g = (unsigned)((which ? 42 : 16) * (1.0f - 0.7f * fy)) + 5,
                           b = (unsigned)((which ? 18 : 12) * (1.0f - fy)) + 5;
            card[y * CARD_W + x] = r | g << 8 | b << 16 | 0xFF000000u;
        }
    const char *numeral = which ? "II" : "I";
    /* angka Romawi besar di tengah kartu (font judul, digambar ke buffer kartu) */
    const MenuFont *f = &font_title;
    int x = (CARD_W - text_width(f, numeral) * 2) / 2;
    for (const char *s = numeral; *s; s++) {
        const MenuGlyph *g = &f->g[*s - 32];
        for (int gy = 0; gy < g->h * 2; gy++)
            for (int gx = 0; gx < g->w * 2; gx++) {
                const int px = x + g->x * 2 + gx, py = CARD_H / 2 - f->ascent + g->y * 2 + gy;
                if (px < 0 || px >= CARD_W || py < 0 || py >= CARD_H) continue;
                const unsigned a = f->px[g->off + (gy / 2) * g->w + gx / 2];
                if (a) card[py * CARD_W + px] = blend(card[py * CARD_W + px], rgb(GOLD), a);
            }
        x += g->adv * 2;
    }
}

int menu_prepare(MenuState *m) {
    m->bg_cache = malloc(sizeof(uint32_t) * MENU_W * MENU_H);
    if (!m->bg_cache) return 0;
    if (m->background.px) {
        cover_fit(&m->background, m->bg_cache, MENU_W, MENU_H);
        for (int y = 0; y < MENU_H; y++)   /* digelapkan, lebih gelap ke bawah agar teks terbaca */
            for (int x = 0; x < MENU_W; x++) m->bg_cache[y * MENU_W + x] = scale(m->bg_cache[y * MENU_W + x], (unsigned)(110 - 60 * y / MENU_H));
    } else default_background(m->bg_cache);
    for (int i = 0; i < 2; i++) {
        m->card_cache[i] = malloc(sizeof(uint32_t) * CARD_W * CARD_H);
        if (!m->card_cache[i]) return 0;
        if (m->cover[i].px) cover_fit(&m->cover[i], m->card_cache[i], CARD_W, CARD_H);
        else default_card(m->card_cache[i], i);
    }
    return 1;
}
void menu_free(MenuState *m) {
    free(m->bg_cache); m->bg_cache = NULL;
    for (int i = 0; i < 2; i++) { free(m->card_cache[i]); m->card_cache[i] = NULL; }
}

int menu_step(MenuState *m, int sel) {
    int moving = 0;
    for (int i = 0; i < MENU_ITEMS; i++) {
        const float target = i == sel ? 1.0f : 0.0f, d = target - m->anim[i];
        if (d > 0.004f || d < -0.004f) { m->anim[i] += d * 0.25f; moving = 1; } else m->anim[i] = target;
    }
    if (m->fade < 1.0f) { m->fade += (1.0f - m->fade) * 0.15f; if (m->fade > 0.995f) m->fade = 1.0f; moving = 1; }
    return moving;
}

static const char *const card_title[2] = { "God of War", "God of War II" };

void menu_draw(const MenuState *m, int sel, uint32_t *dst, int stride, const char *message) {
    for (int y = 0; y < MENU_H; y++) memcpy(dst + y * stride, m->bg_cache + y * MENU_W, MENU_W * 4);
    text(dst, stride, &font_title, 80, 28, "GOD OF WAR", GOLD, 255);
    text(dst, stride, &font_text, 84, 28 + font_title.height, "Collection", 0xE8E0D0, 220);
    rect(dst, stride, 80, 28 + font_title.height + font_text.height + 8, 420, 2, GOLD, 160);

    for (int i = 0; i < 2; i++) {
        const float a = m->anim[i];
        const int x = MENU_W / 2 + (i ? CARD_GAP / 2 : -CARD_GAP / 2 - CARD_W), y = CARD_Y - (int)(LIFT * a);
        const unsigned light = (unsigned)(150 + 106 * a);   /* kartu tidak terpilih diredupkan */
        rect(dst, stride, x + 10, y + 14, CARD_W, CARD_H, 0x000000, 120);   /* bayangan */
        for (int j = 0; j < CARD_H; j++) {
            const int py = y + j; if (py < 0 || py >= MENU_H) continue;
            const uint32_t *src = m->card_cache[i] + j * CARD_W;
            uint32_t *row = dst + py * stride + x;
            for (int k = 0; k < CARD_W; k++) row[k] = scale(src[k], light);
        }
        /* pita judul di bawah kartu */
        rect(dst, stride, x, y + CARD_H - 70, CARD_W, 70, 0x000000, 150);
        text_center(dst, stride, &font_card, x + CARD_W / 2, y + CARD_H - 70 + (70 - font_card.height) / 2, card_title[i], 0xF4EEE0, 255);
        if (a > 0.01f) {
            frame(dst, stride, x, y, CARD_W, CARD_H, 4, GOLD, (unsigned)(255 * a));
            for (int g = 1; g <= 4; g++)   /* cahaya memudar di luar bingkai */
                frame(dst, stride, x - 4 - 2 * (g - 1), y - 4 - 2 * (g - 1), CARD_W + 8 + 4 * (g - 1), CARD_H + 8 + 4 * (g - 1), 2, GOLD, (unsigned)(70 * a / g));
        }
    }

    /* tombol launcher Vita */
    {
        const char *label = "Menu koleksi asli (launcher Vita)";
        const float a = m->anim[2];
        const int w = text_width(&font_text, label) + 60, h = font_text.height + 20, x = (MENU_W - w) / 2, y = CARD_Y + CARD_H + 40;
        rect(dst, stride, x, y, w, h, a > 0.5f ? 0x5A1410 : 0x1A0E0C, (unsigned)(170 + 60 * a));
        frame(dst, stride, x, y, w, h, 2, a > 0.01f ? GOLD : 0x6A5A40, (unsigned)(120 + 135 * a));
        text_center(dst, stride, &font_text, MENU_W / 2, y + 10, label, a > 0.5f ? 0xFFFFFF : 0xC8BEB0, 255);
    }

    const char *hint = "(A) Mulai    (+) Keluar    Arah: pilih    Saat film: (+) lewati";
    text_center(dst, stride, &font_text, MENU_W / 2, MENU_H - 40, hint, 0xD8D0C0, 230);
    if (message && *message) text_center(dst, stride, &font_text, MENU_W / 2, CARD_Y - 40, message, 0xFF8070, 255);
    if (!m->cover[0].px || !m->cover[1].px) {
        const char *note = "Sampul sendiri: folder sampul/ (gow1.png, gow2.png)";
        text(dst, stride, &font_text, MENU_W - 60 - text_width(&font_text, note), 40, note, 0x9A9080, 200);
    }

    if (m->fade < 1.0f) {   /* muncul dari hitam */
        const unsigned k = (unsigned)(256 * m->fade);
        for (int y = 0; y < MENU_H; y++) for (int x = 0; x < MENU_W; x++) dst[y * stride + x] = scale(dst[y * stride + x], k);
    }
}

/* ================= tampilan launcher asli =================
   Gambar: System/AppSel_Bg_US.tga dkk. dari dump pengguna (latar 960x540 24-bit, ikon 32-bit). Layar Vita 960x544
   direntang ke 1280x720 seperti saat launcher asli berjalan di port. Posisi pusat ikon (koordinat Vita) dicocokkan
   piksel demi piksel antara ikon asli dan tangkapan layar launcher asli (galat rata-rata 5-6 dari 255, JPEG):
     God of War (278, 278), God of War II (682, 278) = 480 -+ 202; Credits (480, 408).
   (Perhitungan posisi di kode eboot fn_860022B8 memakai matriks 3D dan belum diurai.)
   Selection_Indicator.tga digambar di tengah ikon terpilih [belum pasti: bentuk/posisi indikator asli belum diukur]. */
#define VITA_W 960.0f
#define VITA_H 544.0f
static const float orig_center[4][2] = { { 0, 0 }, { 278.0f, 278.0f }, { 682.0f, 278.0f }, { 480.0f, 408.0f } };

static void scale_image(const MenuImage *src, MenuImage *dst, int w, int h) {   /* bilinear, mempertahankan alpha */
    dst->w = w; dst->h = h; dst->px = malloc(sizeof(uint32_t) * (size_t)w * h);
    if (!dst->px) return;
    const float sx = (float)src->w / w, sy = (float)src->h / h;
    for (int y = 0; y < h; y++) {
        float fy = (y + 0.5f) * sy - 0.5f; if (fy < 0) fy = 0;
        int y0 = (int)fy; if (y0 > src->h - 1) y0 = src->h - 1;
        const int y1 = y0 + 1 < src->h ? y0 + 1 : y0; const unsigned ty = (unsigned)((fy - y0) * 256);
        for (int x = 0; x < w; x++) {
            float fx = (x + 0.5f) * sx - 0.5f; if (fx < 0) fx = 0;
            int x0 = (int)fx; if (x0 > src->w - 1) x0 = src->w - 1;
            const int x1 = x0 + 1 < src->w ? x0 + 1 : x0; const unsigned tx = (unsigned)((fx - x0) * 256);
            const uint32_t a = src->px[y0 * src->w + x0], b = src->px[y0 * src->w + x1], c = src->px[y1 * src->w + x0], d = src->px[y1 * src->w + x1];
            uint32_t out = 0;
            for (int sh = 0; sh < 32; sh += 8) {
                const unsigned top = (((a >> sh) & 0xFF) * (256 - tx) + ((b >> sh) & 0xFF) * tx) >> 8;
                const unsigned bot = (((c >> sh) & 0xFF) * (256 - tx) + ((d >> sh) & 0xFF) * tx) >> 8;
                out |= ((top * (256 - ty) + bot * ty) >> 8) << sh;
            }
            dst->px[y * w + x] = out;
        }
    }
}

int menu_original_prepare(MenuOriginalLayout *l, const MenuImage *img) {
    memset(l, 0, sizeof *l);
    for (int i = 0; i < 4; i++) if (!img[i].px) return 0;   /* latar + tiga ikon wajib */
    const float kx = MENU_W / VITA_W, ky = MENU_H / VITA_H;
    for (int i = 0; i < 6; i++) {
        if (!img[i].px) continue;
        const int full = i == 0 || i == 5;   /* latar: penuh layar */
        scale_image(&img[i], &l->scaled[i], full ? MENU_W : (int)(img[i].w * kx + 0.5f), full ? MENU_H : (int)(img[i].h * ky + 0.5f));
        if (!l->scaled[i].px) return 0;
        if (i >= 1 && i <= 3) {
            l->x[i] = (int)(orig_center[i][0] * kx) - l->scaled[i].w / 2;
            l->y[i] = (int)(orig_center[i][1] * ky) - l->scaled[i].h / 2;
        }
    }
    /* Selection_Indicator.tga (264x176, bilah atas dan bawah). Diukur dari tangkapan layar asli dengan God of War II
       terpilih: lebar = ukuran asli, tinggi direntang hingga bilah membingkai ikon (176 -> +-151 piksel Vita untuk
       ikon setinggi 148), pusat = pusat ikon. Tinggi untuk ikon lain = tinggi ikon + 3 [belum pasti: hanya GoW II yang
       sudah diukur]. */
    if (img[4].px)
        for (int i = 0; i < 3; i++)
            scale_image(&img[4], &l->indicator[i], (int)(img[4].w * kx + 0.5f), (int)((img[1 + i].h + 3) * ky + 0.5f));
    return 1;
}
void menu_original_free(MenuOriginalLayout *l) {
    for (int i = 0; i < 6; i++) { free(l->scaled[i].px); l->scaled[i].px = NULL; }
    for (int i = 0; i < 3; i++) { free(l->indicator[i].px); l->indicator[i].px = NULL; }
}

static void blit_alpha(uint32_t *dst, int stride, const MenuImage *im, int x0, int y0, unsigned alpha) {
    for (int y = 0; y < im->h; y++) {
        const int py = y0 + y; if (py < 0 || py >= MENU_H) continue;
        for (int x = 0; x < im->w; x++) {
            const int px = x0 + x; if (px < 0 || px >= MENU_W) continue;
            const uint32_t s = im->px[y * im->w + x];
            const unsigned a = (s >> 24) * alpha / 255;
            if (a) dst[py * stride + px] = blend(dst[py * stride + px], s, a);
        }
    }
}

void menu_draw_original(const MenuOriginalLayout *l, int sel, float pulse, float fade, uint32_t *dst, int stride) {
    for (int y = 0; y < MENU_H; y++) {
        const uint32_t *src = l->scaled[0].px + y * MENU_W;
        uint32_t *row = dst + y * stride;
        for (int x = 0; x < MENU_W; x++) row[x] = src[x] | 0xFF000000u;
    }
    const int item = sel + 1;   /* 0 GOW1, 1 GOW2, 2 Credits -> ORIG_GOW1.. */
    for (int i = 1; i <= 3; i++) blit_alpha(dst, stride, &l->scaled[i], l->x[i], l->y[i], 255);
    if (l->indicator[sel].px) {   /* [belum pasti] kedip: tangkapan layar asli menunjukkan penanda penuh (tanpa kedip terukur) */
        const MenuImage *ind = &l->indicator[sel];
        (void)pulse;
        blit_alpha(dst, stride, ind, l->x[item] + l->scaled[item].w / 2 - ind->w / 2, l->y[item] + l->scaled[item].h / 2 - ind->h / 2, 255);
    }
    if (!l->indicator[sel].px) frame(dst, stride, l->x[item], l->y[item], l->scaled[item].w, l->scaled[item].h, 2, GOLD, (unsigned)(120 + 100 * pulse));
    if (fade < 1.0f) {
        const unsigned k = (unsigned)(256 * fade);
        for (int y = 0; y < MENU_H; y++) for (int x = 0; x < MENU_W; x++) dst[y * stride + x] = scale(dst[y * stride + x], k);
    }
}

/* teks berskala (sampel terdekat dari font_text) */
static void text_scaled(uint32_t *dst, int stride, const MenuFont *f, int x, int y, const char *s, float k, uint32_t color) {
    const uint32_t col = rgb(color);
    float fx = (float)x;
    for (; *s; s++) {
        const unsigned c = (unsigned char)*s;
        if (c < 32 || c >= 127) continue;
        const MenuGlyph *g = &f->g[c - 32];
        const int gw = (int)(g->w * k + 0.5f), gh = (int)(g->h * k + 0.5f);
        for (int gy = 0; gy < gh; gy++) {
            const int py = y + (int)(g->y * k) + gy; if (py < 0 || py >= MENU_H) continue;
            for (int gx = 0; gx < gw; gx++) {
                const int px = (int)fx + (int)(g->x * k) + gx; if (px < 0 || px >= MENU_W) continue;
                const int sx = (int)(gx / k), sy = (int)(gy / k);
                if (sx >= g->w || sy >= g->h) continue;
                const unsigned a = f->px[g->off + sy * g->w + sx];
                if (a) dst[py * stride + px] = blend(dst[py * stride + px], col, a);
            }
        }
        fx += g->adv * k;
    }
}
static int text_width_scaled(const MenuFont *f, const char *s, float k) { return (int)(text_width(f, s) * k); }

/* [belum pasti] arti nilai gap di tabel kredit eboot: dipakai sebagai jarak tambahan dalam satuan tinggi baris */
#define CREDIT_BASE 0.85f
float menu_credits_height(const MenuCreditLine *lines, int count) {
    float h = 0;
    for (int i = 0; i < count; i++) {
        int extra = 0;
        for (const char *t = lines[i].text; *t; t++) extra += *t == '\n';
        h += font_text.height * lines[i].scale * CREDIT_BASE * (1.0f + extra + lines[i].gap * 0.5f);
    }
    return h;
}
void menu_draw_credits(const MenuOriginalLayout *l, const MenuCreditLine *lines, int count, float scroll, uint32_t *dst, int stride) {
    const MenuImage *bg = l->scaled[5].px ? &l->scaled[5] : &l->scaled[0];
    for (int y = 0; y < MENU_H; y++) {
        const uint32_t *src = bg->px + y * MENU_W;
        uint32_t *row = dst + y * stride;
        for (int x = 0; x < MENU_W; x++) row[x] = scale(src[x], l->scaled[5].px ? 256 : 110);
    }
    float y = MENU_H - scroll;
    for (int i = 0; i < count && y < MENU_H; i++) {
        const float k = lines[i].scale * CREDIT_BASE, lh = font_text.height * k;
        /* teks bisa lebih dari satu baris ('\n') */
        const char *t = lines[i].text; char buf[160];
        while (*t) {
            const char *e = strchr(t, '\n'); size_t n = e ? (size_t)(e - t) : strlen(t);
            if (n >= sizeof buf) n = sizeof buf - 1;
            memcpy(buf, t, n); buf[n] = 0;
            if (y + lh > 0 && y < MENU_H) text_scaled(dst, stride, &font_text, MENU_W / 2 - text_width_scaled(&font_text, buf, k) / 2, (int)y, buf, k, i ? 0xF0E6D0 : GOLD);
            t += n; if (*t == '\n') { t++; y += lh; }
        }
        y += lh * (1.0f + lines[i].gap * 0.5f);
    }
    const char *hint = "(B) Kembali";
    text(dst, stride, &font_text, MENU_W - 60 - text_width(&font_text, hint), MENU_H - 40, hint, 0xD8D0C0, 220);
}
