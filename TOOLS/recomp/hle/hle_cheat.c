/* hle_cheat.c — kait cheat (antarmuka dipakai hle_io.c/hle_stdio.c dan armrecomp.py --hook).
   God of War Collection belum punya cheat: semua kait netral. */
#include "recomp_funcs.h"
#include <stddef.h>
uint8_t *hle_cheat_overlay(const char *path) { (void)path; return NULL; }
void hle_cheat_patch(const uint8_t *overlay, uint64_t off, uint8_t *dst, size_t n) { (void)overlay; (void)off; (void)dst; (void)n; }
int hle_cheat_hook(CPU *c, uint32_t fn) { (void)c; (void)fn; return 0; }
