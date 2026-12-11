/* pratinjau menu awal di PC: cc -O2 -I SOURCE/PLATFORM/switch -I THIRD_PARTY/stb TOOLS/menu/preview.c
   SOURCE/PLATFORM/switch/menu_draw.c -o preview && ./preview keluar.png [latar.png sampul1.png sampul2.png] [pilihan] */
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#include "menu_draw.h"
#include <stdio.h>
#include <stdlib.h>
static MenuImage load(const char *p) {
    MenuImage im = { 0 }; int n;
    if (p && *p && strcmp(p, "-")) im.px = (uint32_t *)stbi_load(p, &im.w, &im.h, &n, 4);
    return im;
}
int main(int argc, char **argv) {
    MenuState m = { 0 };
    if (argc > 4) { m.background = load(argv[2]); m.cover[0] = load(argv[3]); m.cover[1] = load(argv[4]); }
    const int sel = argc > 5 ? atoi(argv[5]) : 0;
    if (!menu_prepare(&m)) return 1;
    m.fade = 1; for (int i = 0; i < 60; i++) menu_step(&m, sel);
    static uint32_t buf[MENU_W * MENU_H];
    menu_draw(&m, sel, buf, MENU_W, NULL);
    return !stbi_write_png(argv[1], MENU_W, MENU_H, 4, buf, MENU_W * 4);
}
