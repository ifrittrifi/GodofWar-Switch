/* menu_assets.c — baca gambar launcher asli dari dump pengguna (tidak dibawa NRO).
   Launcher Vita (eboot.elf) memuat: System/AppSel_Bg_%s.tga, System/Icon_GOW1_%s.tga, System/Icon_GOW2_%s.tga,
   System/Icon_Credits_%s.tga, System/Selection_Indicator.tga, System/Credits_Bg.tga (string di eboot, log
   "Opening:System\Icon_GOW1_US.tga"). %s = kode bahasa dari tabel eboot (0x86087138: JA, US, FR, ...), indeks =
   SCE_SYSTEM_PARAM_ID_LANG; port memakai 1 = US. Berkas dicari lepas di PCSA00126/System/, lalu di System.psarc.
   PSARC: header 32 byte big-endian, entri TOC 30 byte, tabel ukuran blok u16, blok zlib atau mentah.
   TGA: tipe 2 (mentah) atau 10 (RLE), 24/32 bit, BGRA. */
#include "menu_assets.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <zlib.h>

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static uint64_t be40(const uint8_t *p) { return (uint64_t)p[0] << 32 | be32(p + 1); }

static uint8_t *read_file(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); const long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = n > 0 ? malloc((size_t)n) : NULL;
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); b = NULL; }
    fclose(f);
    if (b) *size = (size_t)n;
    return b;
}

/* ---- PSARC */
typedef struct { FILE *f; uint32_t files, block_size, entry_size, toc_len; uint8_t *toc; uint16_t *blocks; uint32_t nblocks; char **names; uint8_t *manifest; } Psarc;

static int psarc_read_entry(Psarc *p, uint32_t idx, uint8_t **out, size_t *out_size) {
    const uint8_t *e = p->toc + 32 + (size_t)idx * p->entry_size;
    const uint32_t first = be32(e + 16);
    const uint64_t size = be40(e + 20), offset = be40(e + 25);
    uint8_t *dst = malloc(size + 1), *tmp = malloc(p->block_size);   /* +1: penutup 0 untuk manifest */
    if (!dst || !tmp) { free(dst); free(tmp); return 0; }
    uint64_t done = 0, pos = offset;
    for (uint32_t b = first; done < size && b < p->nblocks; b++) {
        const uint32_t stored = p->blocks[b] ? p->blocks[b] : p->block_size;
        const uint64_t want = size - done < p->block_size ? size - done : p->block_size;
        fseek(p->f, (long)pos, SEEK_SET);
        if (fread(tmp, 1, stored, p->f) != stored) break;
        pos += stored;
        if (stored != want && tmp[0] == 0x78) {   /* blok zlib */
            uLongf n = (uLongf)want;
            if (uncompress(dst + done, &n, tmp, stored) != Z_OK || n != want) break;
        } else memcpy(dst + done, tmp, (size_t)want);
        done += want;
    }
    free(tmp);
    if (done != size) { free(dst); return 0; }
    dst[size] = 0;
    *out = dst; *out_size = (size_t)size;
    return 1;
}

static int psarc_open(Psarc *p, const char *path) {
    memset(p, 0, sizeof *p);
    p->f = fopen(path, "rb");
    if (!p->f) return 0;
    uint8_t h[32];
    if (fread(h, 1, 32, p->f) != 32 || memcmp(h, "PSAR", 4) || memcmp(h + 8, "zlib", 4)) goto fail;
    p->toc_len = be32(h + 12); p->entry_size = be32(h + 16); p->files = be32(h + 20); p->block_size = be32(h + 24);
    if (p->toc_len < 32 || p->entry_size < 30 || !p->files || p->block_size > 0x10000 || !p->block_size) goto fail;
    p->toc = malloc(p->toc_len);
    if (!p->toc) goto fail;
    fseek(p->f, 0, SEEK_SET);
    if (fread(p->toc, 1, p->toc_len, p->f) != p->toc_len) goto fail;
    const size_t table = 32 + (size_t)p->files * p->entry_size;
    if (table > p->toc_len) goto fail;
    p->nblocks = (uint32_t)((p->toc_len - table) / 2);
    p->blocks = malloc(sizeof(uint16_t) * (p->nblocks ? p->nblocks : 1));
    if (!p->blocks) goto fail;
    for (uint32_t i = 0; i < p->nblocks; i++) p->blocks[i] = (uint16_t)(p->toc[table + 2 * i] << 8 | p->toc[table + 2 * i + 1]);
    /* entri 0 = manifest: nama berkas entri 1..n dipisah baris baru */
    uint8_t *man; size_t man_size;
    if (!psarc_read_entry(p, 0, &man, &man_size)) goto fail;
    p->manifest = man;
    p->names = calloc(p->files, sizeof(char *));
    if (!p->names) goto fail;
    char *s = (char *)man; uint32_t k = 1;
    for (size_t i = 0; i <= man_size && k < p->files; i++)
        if (i == man_size || man[i] == '\n' || man[i] == 0) {
            man[i] = 0;   /* man[man_size] = 0 dari psarc_read_entry */
            if (*s) p->names[k++] = s;
            s = (char *)man + i + 1;
        }
    return 1;
fail:
    if (p->f) fclose(p->f);
    free(p->toc); free(p->blocks); free(p->manifest);
    memset(p, 0, sizeof *p);
    return 0;
}

static int same_path(const char *a, const char *b) {   /* tanpa beda huruf besar, '/' == '\\', abaikan '/' di depan */
    while (*a == '/' || *a == '\\') a++;
    while (*b == '/' || *b == '\\') b++;
    for (; *a && *b; a++, b++) {
        const char x = *a == '\\' ? '/' : *a, y = *b == '\\' ? '/' : *b;
        if ((x | 0x20) != (y | 0x20) && x != y) return 0;
    }
    return !*a && !*b;
}

/* ---- TGA */
static int tga_decode(const uint8_t *d, size_t n, MenuImage *im) {
    if (n < 18) return 0;
    const int id_len = d[0], cmap = d[1], type = d[2], w = d[12] | d[13] << 8, h = d[14] | d[15] << 8, bpp = d[16], desc = d[17];
    if (cmap || (type != 2 && type != 10) || (bpp != 32 && bpp != 24) || !w || !h) return 0;
    const int bytes = bpp / 8;
    uint32_t *px = malloc(sizeof(uint32_t) * (size_t)w * h);
    if (!px) return 0;
    const uint8_t *s = d + 18 + id_len, *end = d + n;
    size_t i = 0, total = (size_t)w * h;
#define TGA_PIX(p) ((uint32_t)(p)[2] | (uint32_t)(p)[1] << 8 | (uint32_t)(p)[0] << 16 | (uint32_t)(bytes == 4 ? (p)[3] : 255) << 24)
    if (type == 2) {
        if (s + total * bytes > end) { free(px); return 0; }
        for (; i < total; i++, s += bytes) px[i] = TGA_PIX(s);
    } else {
        while (i < total && s < end) {
            const int c = *s++, count = (c & 0x7F) + 1;
            if (c & 0x80) { if (s + bytes > end) break; const uint32_t v = TGA_PIX(s); s += bytes; for (int k = 0; k < count && i < total; k++) px[i++] = v; }
            else for (int k = 0; k < count && i < total && s + bytes <= end; k++, s += bytes) px[i++] = TGA_PIX(s);
        }
        if (i < total) { free(px); return 0; }
    }
#undef TGA_PIX
    if (!(desc & 0x20))   /* asal kiri bawah: balik baris */
        for (int y = 0; y < h / 2; y++)
            for (int x = 0; x < w; x++) { uint32_t t = px[y * w + x]; px[y * w + x] = px[(h - 1 - y) * w + x]; px[(h - 1 - y) * w + x] = t; }
    im->px = px; im->w = w; im->h = h;
    return 1;
}

int menu_load_original(const char *game_root, const char *lang, MenuOriginal *o) {
    static const char *const names[ORIG_COUNT] = { "System/AppSel_Bg_%s.tga", "System/Icon_GOW1_%s.tga", "System/Icon_GOW2_%s.tga",
        "System/Icon_Credits_%s.tga", "System/Selection_Indicator.tga", "System/Credits_Bg.tga" };
    memset(o, 0, sizeof *o);
    char path[512];
    snprintf(path, sizeof path, "%s/System.psarc", game_root);
    Psarc arc; const int have_arc = psarc_open(&arc, path);
    int loaded = 0;
    for (int i = 0; i < ORIG_COUNT; i++) {
        char rel[128]; snprintf(rel, sizeof rel, names[i], lang);
        uint8_t *data = NULL; size_t size = 0;
        snprintf(path, sizeof path, "%s/%s", game_root, rel);
        data = read_file(path, &size);
        for (uint32_t k = 1; !data && have_arc && k < arc.files; k++)
            if (arc.names[k] && same_path(arc.names[k], rel) && !psarc_read_entry(&arc, k, &data, &size)) data = NULL;
        if (data && tga_decode(data, size, &o->img[i])) loaded++;
        else fprintf(stderr, "[menu] %s tidak ditemukan/terbaca\n", rel);
        free(data);
    }
    if (have_arc) { fclose(arc.f); free(arc.toc); free(arc.blocks); free(arc.names); free(arc.manifest); }
    return loaded;
}

/* ---- kredit launcher dari eboot.elf pengguna.
   Tabel entri 16 byte { float ukuran, char *teks, float jarak, u32 } mulai di data+0x6CC (eboot PCSA00126, hasil dump
   berbasis 0x81000000: 0x810866CC; rebase port: 0x860866CC). Entri pertama "God of War^ Collection" dipakai sebagai
   pemeriksa; tabel berakhir sebelum tabel kode bahasa ("JA", "US", ...). '^' dan '{' adalah karakter khusus font
   launcher (dugaan: merek/hak cipta) [belum pasti] — '{' ditulis "(C)", '^' diganti spasi/dihapus. */
static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
int menu_load_credits(const char *game_root, MenuCreditLine **out, char **storage) {
    *out = NULL; *storage = NULL;
    char path[512]; snprintf(path, sizeof path, "%s/eboot.elf", game_root);
    size_t n = 0; uint8_t *d = read_file(path, &n);
    if (!d || n < 0x34 || memcmp(d, "\x7f" "ELF", 4)) { free(d); return 0; }
    const uint32_t phoff = le32(d + 0x1C); const int phnum = d[0x2C] | d[0x2D] << 8;
    uint32_t seg_v[8], seg_o[8], seg_s[8]; int segs = 0;
    for (int i = 0; i < phnum && segs < 8 && phoff + 32u * (i + 1) <= n; i++) {
        const uint8_t *ph = d + phoff + 32 * i;
        if (le32(ph) != 1) continue;   /* PT_LOAD */
        seg_o[segs] = le32(ph + 4); seg_v[segs] = le32(ph + 8); seg_s[segs] = le32(ph + 16); segs++;
    }
    if (segs < 2) { free(d); return 0; }
#define V2O(v, res) do { res = 0; for (int s_ = 0; s_ < segs; s_++) if ((v) >= seg_v[s_] && (v) < seg_v[s_] + seg_s[s_] && seg_o[s_] + ((v) - seg_v[s_]) < n) res = seg_o[s_] + ((v) - seg_v[s_]); } while (0)
    uint32_t off; V2O(seg_v[1] + 0x6CC, off);
    MenuCreditLine *lines = calloc(512, sizeof *lines);
    char *text = malloc(64 * 1024); size_t used = 0; int count = 0;
    while (lines && text && off && off + 16 <= n && count < 512) {
        float scale, gap; memcpy(&scale, d + off, 4); memcpy(&gap, d + off + 8, 4);
        uint32_t so; V2O(le32(d + off + 4), so);
        if (!so || !(scale > 0.1f && scale < 10.0f)) break;
        const char *src = (const char *)d + so;
        if (count == 0 && strncmp(src, "God of War", 10)) break;   /* bukan tabel yang diharapkan */
        lines[count].text = text + used; lines[count].scale = scale; lines[count].gap = gap;
        for (; *src && used < 64 * 1024 - 8; src++) {
            if (*src == '^') { if (src[1] && src[1] != ' ') text[used++] = ' '; continue; }
            if (*src == '{') { memcpy(text + used, "(C) ", 4); used += 4; continue; }
            text[used++] = *src;
        }
        text[used++] = 0;
        count++; off += 16;
    }
#undef V2O
    free(d);
    if (!count) { free(lines); free(text); return 0; }
    *out = lines; *storage = text;
    return count;
}
