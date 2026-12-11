/* pratinjau tampilan launcher asli di PC: cc -O2 -I SOURCE/PLATFORM/switch -I THIRD_PARTY/stb TOOLS/menu/preview_asli.c
   SOURCE/PLATFORM/switch/menu_draw.c SOURCE/PLATFORM/switch/menu_assets.c -lz -o preview_asli
   ./preview_asli <folder PCSA00126> menu.png kredit.png [pilihan] */
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#include "menu_assets.h"
#include <stdio.h>
#include <stdlib.h>
int main(int argc, char **argv) {
    if (argc < 4) return 2;
    MenuOriginal o; const int n = menu_load_original(argv[1], "US", &o);
    printf("gambar terbaca: %d\n", n);
    MenuOriginalLayout l;
    if (!menu_original_prepare(&l, o.img)) { printf("tata letak gagal\n"); return 1; }
    static uint32_t buf[MENU_W * MENU_H];
    menu_draw_original(&l, argc > 4 ? atoi(argv[4]) : 0, 1.0f, 1.0f, buf, MENU_W);
    stbi_write_png(argv[2], MENU_W, MENU_H, 4, buf, MENU_W * 4);
    MenuCreditLine *lines; char *store; const int c = menu_load_credits(argv[1], &lines, &store);
    printf("baris kredit: %d, tinggi %.0f\n", c, menu_credits_height(lines, c));
    menu_draw_credits(&l, lines, c, 600.0f, buf, MENU_W);
    stbi_write_png(argv[3], MENU_W, MENU_H, 4, buf, MENU_W * 4);
    return 0;
}
