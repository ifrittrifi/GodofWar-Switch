#pragma once
#include <stdint.h>
#include <pthread.h>
typedef struct GHeap { uint32_t base, end, free_head, used; pthread_mutex_t lock; } GHeap;
void gheap_init(GHeap *h, uint32_t base, uint32_t size);
uint32_t gheap_malloc(GHeap *h, uint32_t size);
uint32_t gheap_memalign(GHeap *h, uint32_t align, uint32_t size);
void gheap_free(GHeap *h, uint32_t p);
uint32_t gheap_usable(GHeap *h, uint32_t p);
void gheap_each_used(GHeap *h, void (*fn)(uint32_t user, uint32_t size, void *arg), void *arg);

/* Tata letak ruang alamat guest (pilihan runtime, bukan dari Vita):
   0x80100000–0x8014FFFF  libc.elf      0x80200000–0x80231FFF  libfios2.elf
   0x81000000–0x8166C757  gow1.elf      0x83000000–0x8367DEF7  gow2.elf
   0x86000000–0x8617D5B3  eboot.elf (launcher)   — lihat TOOLS/ci/recompile.sh
   0x8F000000–0x8F0FFFFF  variabel import HLE (lihat recomp_vars.h)
   0x90000000–0xCFFFFFFF  heap utama malloc/new + blok memori kernel
   0xE0000000–0xEFFFFFFF  stack thread guest */
#define GUEST_HEAP_BASE  0x90000000u
#define GUEST_WINDOW_LOW 0x80000000u   /* image modul: 0x80000000–GUEST_HEAP_BASE (selain area variabel HLE 0x8F000000) */
#ifdef __SWITCH__
/* Switch: seluruh ruang guest = satu blok host [GUEST_WINDOW_BASE, GUEST_STACK_END) → heap 512 MB, stack 128 MB */
#define GUEST_WINDOW_BASE 0x80000000u
#define GUEST_HEAP_SIZE  0x20000000u
#define GUEST_STACK_BASE 0xB0000000u
#define GUEST_STACK_END  0xB8000000u
#else
#define GUEST_HEAP_SIZE  0x40000000u
#define GUEST_STACK_BASE 0xE0000000u
#define GUEST_STACK_END  0xF0000000u
#endif
extern GHeap g_heap;
