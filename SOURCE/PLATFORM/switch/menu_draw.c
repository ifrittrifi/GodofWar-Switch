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
