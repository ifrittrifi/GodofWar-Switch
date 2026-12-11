/* menu_assets.h — gambar launcher asli (TGA dari dump pengguna) untuk menu awal */
#pragma once
#include "menu_draw.h"
enum { ORIG_BG, ORIG_GOW1, ORIG_GOW2, ORIG_CREDITS, ORIG_INDICATOR, ORIG_CREDITS_BG, ORIG_COUNT };
typedef struct { MenuImage img[ORIG_COUNT]; } MenuOriginal;
/* mengembalikan jumlah gambar yang terbaca; game_root = folder PCSA00126, lang = "US" dst. */
int menu_load_original(const char *game_root, const char *lang, MenuOriginal *o);
/* baris kredit launcher dari PCSA00126/eboot.elf; *storage menampung teks (bebaskan bersama *out) */
int menu_load_credits(const char *game_root, MenuCreditLine **out, char **storage);
