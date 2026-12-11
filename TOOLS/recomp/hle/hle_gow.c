/* hle_gow.c — HLE yang dipakai God of War Collection (PCSA00126) dan belum ada di basis Toukiden/Senran.
   Pemanggil yang dicek dari disassembly (TOOLS/ci/recompile.sh, raw.s) dicatat per fungsi.
   [belum pasti] = perilaku belum dibandingkan dengan Vita asli; diberi tanda agar mudah dicari bila ada masalah. */
#include "recomp_funcs.h"
void rt_hard_exit(int code);   /* main_boot.c */
#include "hle_util.h"
#include "guest_io.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <errno.h>
#include <unistd.h>
#include <sys/stat.h>

#define RET(v) do { c->r[0] = (uint32_t)(v); return; } while (0)
int hle_host_fd(uint32_t g);                 /* hle_io.c */
void hlen_sceCtrlReadBufferPositive(CPU *c); /* hle_sys.c */
void hlen_sceTouchRead(CPU *c);              /* hle_sys.c */
int rt_exec_program(const char *path);       /* main_boot.c */

/* ---- SceAppMgr */
/* sceAppMgrLoadExec(path, argv, opt): launcher memanggil dengan "app0:GOW1.self" / "app0:GOW2.self"
   (string "app0:%s" + "GOW1.self" di eboot.elf). Proses diganti program itu; tidak kembali bila berhasil. */
void hlen_sceAppMgrLoadExec(CPU *c) {
    const char *p = GSTR(c->r[0]);
    fprintf(stderr, "[appmgr] LoadExec %s\n", p);
    int r = rt_exec_program(p);
    RET(r < 0 ? 0x80802000u : 0u);   /* [belum pasti] kode error; pemanggil hanya membedakan 0 */
}
/* libfios2 (fn_80200A64 dll.) memanggil tanpa argumen dan hanya membandingkan dengan 0: aplikasi ini program game */
void hlen_sceAppMgrIsGameProgram(CPU *c) { RET(1); }

/* ---- SceCtrl / SceTouch: Peek = Read tanpa menunggu sampel baru (Read di sini juga tidak menunggu) */
void hlen_sceCtrlPeekBufferPositive(CPU *c) { hlen_sceCtrlReadBufferPositive(c); }
void hlen_sceTouchPeek(CPU *c) { hlen_sceTouchRead(c); }

/* ---- SceSysmem / Processmgr */
void hlen_sceKernelIsPSVitaTV(CPU *c) { RET(0); }
/* sceKernelPowerTick(type): mencegah layar mati otomatis; tidak berlaku di Switch */
void hlen_sceKernelPowerTick(CPU *c) { RET(0); }
void hlen_sceKernelGetProcessId(CPU *c) { RET(0x10005u); }   /* [belum pasti] nilai UID; hanya diteruskan ke fios overlay */
void hlen_sceKernelExitProcess(CPU *c) { fprintf(stderr, "[guest] ExitProcess(%d)\n", (int32_t)c->r[0]); rt_hard_exit((int)c->r[0]); }
void hlen_sceKernelCallModuleExit(CPU *c) { fprintf(stderr, "[guest] CallModuleExit(%d)\n", (int32_t)c->r[0]); rt_hard_exit((int)c->r[0]); }
/* thread: pengecualian VFP tidak dipakai; afinitas = semua core user (SCE_KERNEL_CPU_MASK_USER_ALL 0x70000) */
void hlen_sceKernelChangeThreadVfpException(CPU *c) { RET(0); }
void hlen_sceKernelGetThreadCpuAffinityMask2(CPU *c) { RET(0x70000u); }

/* ---- SceIofilemgr */
void hlen_sceIoSyncByFd(CPU *c) { int fd = hle_host_fd(c->r[0]); if (fd < 0) RET(0x80010000u | EBADF); fsync(fd); RET(0); }
void hlen_sceIoGetstatByFd(CPU *c) {      /* (fd, SceIoStat*) — tata letak sama dengan sceIoGetstat (hle_io.c) */
    int fd = hle_host_fd(c->r[0]); if (fd < 0) RET(0x80010000u | EBADF);
    struct stat st; if (fstat(fd, &st)) RET(0x80010000u | (uint32_t)errno);
    uint32_t s = c->r[1];
    memset(MEM + s, 0, 0x58);
    ST32(s, (S_ISDIR(st.st_mode) ? 0x1000u : 0x2000u) | 0x01FFu);
    ST32(s + 8, (uint32_t)st.st_size); ST32(s + 12, (uint32_t)((uint64_t)st.st_size >> 32));
    RET(0);
}
/* devctl/ioctl dari libfios2 (info device/blok); belum ada pemanggil yang terbukti perlu hasilnya [belum pasti] */
void hlen_sceIoDevctl(CPU *c) { RET(0x80010000u | ENOTSUP); }
void hlen_sceIoIoctl(CPU *c) { RET(0x80010000u | ENOTSUP); }

/* ---- SceDbg */
void hlen_sceDbgAssertionHandler(CPU *c) {   /* (file, line, stop, component, msg, ...) */
    fprintf(stderr, "[assert] %s:%u %s\n", c->r[0] ? GSTR(c->r[0]) : "?", c->r[1], c->r[4] ? GSTR(c->r[4]) : "");
    RET(0);
}

/* ---- SceAudio: sisa sampel di port. Switch: audren memegang antrean sendiri, jadi dianggap habis [belum pasti] */
void hlen_sceAudioOutGetRestSample(CPU *c) { RET(0); }

/* ---- SceRtcUser (detik/tick sejak 0001-01-01, resolusi 1 µs — sama dengan sceRtcGetCurrentTick di hle_time.c) */
#define RTC_EPOCH_US 62135596800000000ull   /* 0001-01-01 → 1970-01-01 dalam µs */
void hlen_sceRtcGetTickResolution(CPU *c) { RET(1000000u); }
void hlen_sceRtcGetTime64_t(CPU *c) {        /* (const SceRtcTick*, SceUInt64 *time) → detik Unix */
    uint64_t t = (uint64_t)LD32(c->r[0]) | ((uint64_t)LD32(c->r[0] + 4) << 32);
    uint64_t s = t >= RTC_EPOCH_US ? (t - RTC_EPOCH_US) / 1000000u : 0;
    ST32(c->r[1], (uint32_t)s); ST32(c->r[1] + 4, (uint32_t)(s >> 32)); RET(0);
}
void hlen_sceRtcSetTime64_t(CPU *c) {        /* (SceRtcTick*, SceUInt64 time) — time di r2:r3 (64-bit, register genap) */
    uint64_t s = (uint64_t)c->r[2] | ((uint64_t)c->r[3] << 32), t = s * 1000000u + RTC_EPOCH_US;
    ST32(c->r[0], (uint32_t)t); ST32(c->r[0] + 4, (uint32_t)(t >> 32)); RET(0);
}
void hlen_sceRtcGetCurrentClock(CPU *c) {    /* (SceDateTime*, int tz_minutes): year,month,day,hour,min,sec (u16) + µs (u32) */
    struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts);
    time_t t = ts.tv_sec + (time_t)(int32_t)c->r[1] * 60;
    struct tm tm; gmtime_r(&t, &tm);
    uint32_t d = c->r[0];
    ST16(d, (uint32_t)(tm.tm_year + 1900)); ST16(d + 2, (uint32_t)(tm.tm_mon + 1)); ST16(d + 4, (uint32_t)tm.tm_mday);
    ST16(d + 6, (uint32_t)tm.tm_hour); ST16(d + 8, (uint32_t)tm.tm_min); ST16(d + 10, (uint32_t)tm.tm_sec);
    ST32(d + 12, (uint32_t)(ts.tv_nsec / 1000));
    RET(0);
}

/* ---- SceFios2User (overlay kernel fios). Pembungkus di libfios2 (fn_80200F30..fn_80200FEC) meneruskan argumen apa adanya.
   Game tidak memasang overlay (tidak ada impor sceFiosOverlay* di eboot/gow1/gow2), jadi daftar overlay selalu kosong. */
void hlen_sceFiosOverlayAddForProcess02(CPU *c) { if (c->r[2]) ST32(c->r[2], 0); RET(0); }
void hlen_sceFiosOverlayRemoveForProcess02(CPU *c) { RET(0); }
void hlen_sceFiosOverlayGetInfoForProcess02(CPU *c) { RET(0x80820000u); }   /* [belum pasti] tidak ada overlay dengan id itu */
void hlen_sceFiosOverlayModifyForProcess02(CPU *c) { RET(0x80820000u); }    /* [belum pasti] */
/* (pid, minOrder, maxOrder, outIds*, maxIds, *actual) — fn_80200F50: dua argumen terakhir dari stack */
void hlen_sceFiosOverlayGetList02(CPU *c) { uint32_t act = STACK_ARG(c, 1); if (act) ST32(act, 0); RET(0); }
/* (pid, flag, inPath, outPath, maxPath, minOrder, maxOrder) — fn_80200F68: maxPath di stack; tanpa overlay hasil = inPath */
void hlen_sceFiosOverlayResolveWithRangeSync02(CPU *c) {
    uint32_t in = c->r[2], out = c->r[3], max = STACK_ARG(c, 0);
    if (!out || !max) RET(0);
    size_t n = strlen(GSTR(in)); if (n >= max) n = max - 1;
    memmove(MEM + out, MEM + in, n); MEM[out + n] = 0;
    RET(0);
}
/* fn_80200FEC: (2, path) → dibandingkan dengan 1; 0 = penjadwal bawaan [belum pasti] */
void hlen_sceFiosOverlayGetRecommendedScheduler02(CPU *c) { RET(0); }
void hlen_sceFiosOverlayThreadSetDisabled02(CPU *c) { RET(0); }
