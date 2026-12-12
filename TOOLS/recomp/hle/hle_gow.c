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
/* sceKernelIsPSVitaTV = 1: satu-satunya pemakai, pembaca input gow1 fn_81108EEC / gow2 setelah 0x8313B4A8, lalu
   memakai jalur PS TV: L1/R1 (0x400/0x800) -> L1/R1 PS2 dan L2/R2 (0x100/0x200) -> L2/R2 PS2 langsung dari tombol.
   Di jalur Vita biasa L2/R2 PS2 hanya dari layar sentuh, yang di Switch tidak ada. Port Switch: ZL/ZR = L2/R2
   (sama dengan gow-collection-nx host_input_nx.cpp). Launcher (eboot) tidak memanggil fungsi ini. */
void hlen_sceKernelIsPSVitaTV(CPU *c) { RET(1); }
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

/* ---- video Bink (cutscene): lewati + laporan
   Pemutar film game (diperiksa dari disassembly):
     gow1 objek 0x8143A938, fungsi per frame fn_810C7300; gow2 objek 0x83453250, fn_830F46BC.
     [obj+0xF4] = handle Bink (0 = tidak ada film); [obj+0xF8] = hitung mundur selesai.
     Saat frame terakhir ([bink+0xC] == [bink+0x8]) game menulis 4 ke [obj+0xF8]; tiap frame dikurangi 1 dan saat
     menjadi 0 game menutup Bink (BinkClose gow2 fn_8317A90C) lalu mengirim pesan selesai ('SMPD', 0x1C).
   Lewati = menulis 1 ke [obj+0xF8] bila film sedang jalan, sehingga game memakai jalur selesai normalnya sendiri.
   Daftar Bink terbuka (kepala daftar, berikutnya di [bink+0xF4]): gow1 0x812B92F0, gow2 0x832E1318
   (thread "Bink Snd" gow1 fn_8114248C / gow2 fn_8317AF48). */
extern int rt_program_id;   /* main_boot.c */
static const uint32_t movie_obj[3] = { 0, 0x8143A938u, 0x83453250u };
static const uint32_t bink_list[3] = { 0, 0x812B92F0u, 0x832E1318u };
#define SKIP_BUTTON 0x0008u   /* START (tombol + Switch) */
static int guest_ptr_ok(uint32_t a) { return a >= 0x81000000u && a < 0xE0000000u; }

/* ---- cheat regen health / magic (config.ini regen_health= / regen_magic=, persen dari maksimum tiap 1 detik).
   Alamat dari kode game:
     Kratos = [[G]+4], G = gow1 0x812A6FA4 (fn_810449FE), gow2 0x832CBAE4 (fn_83013E34, dengan cek NULL).
     health = float [Kratos+H], max = [Kratos+H+4]; H = gow1 0x164, gow2 0x170. Penyetel health game
       (gow1 fn_810357FC, gow2 fn_83035B52) menjepit health ke 0..[+H+4].
     magic gow1 = float [0x812C2764+0x5C], max = float [0x812C27F4 + 0x14 + 4*u8[0x812C2764+0x77]]
       (penambah orb fn_8104554A menjepit ke nilai itu).
     magic gow2 = float [0x832EC198+0x60], max = s16 tabel[u8[0x832EC198+0x87]], tabel = T + ([T+4] >> 12) + 4,
       T = [0x832CBA20] (penambah orb fn_830575B4).
   Health 0 (mati) tidak dipulihkan. Dijalankan dari pembacaan tombol (thread game), paling banyak sekali per detik. */
#ifdef __SWITCH__
float switch_config_regen(int magic);   /* switch_setup.c */
#else
static float switch_config_regen(int magic) { const char *e = getenv(magic ? "GOW_REGEN_MAGIC" : "GOW_REGEN_HEALTH"); return e ? (float)atof(e) : 0.0f; }
#endif
static float ldf(uint32_t a) { float f; uint32_t v = LD32(a); memcpy(&f, &v, 4); return f; }
static void stf(uint32_t a, float f) { uint32_t v; memcpy(&v, &f, 4); ST32(a, v); }
static int gow_magic_addr(int g, uint32_t *cur, float *max) {
    if (g == 1) {
        *cur = 0x812C2764u + 0x5C;
        *max = ldf(0x812C27F4u + 0x14 + 4u * MEM[0x812C2764u + 0x77]);
        return 1;
    }
    const uint32_t t = LD32(0x832CBA20u);
    if (!guest_ptr_ok(t)) return 0;
    const uint32_t off = LD32(t + 4);
    if (!off) return 0;
    const uint32_t tbl = t + (uint32_t)((int32_t)off >> 12) + 4;
    if (!guest_ptr_ok(tbl)) return 0;
    *cur = 0x832EC198u + 0x60;
    *max = (float)(int16_t)(MEM[tbl + 2u * MEM[0x832EC198u + 0x87]] | MEM[tbl + 2u * MEM[0x832EC198u + 0x87] + 1] << 8);
    return 1;
}
/* ---- cheat unlock_everything (config.ini). Dari kode pemeriksa kunci menu:
   gow1 fn_810132A6: item terkunci bila bit tertentu di [0x812C2EE8] nol (0x7, 0x6, 0x4, 0x8, 0x10); fn_81063234 menurunkan
     variabel HUD ([0x812A681C]): Costumes_Unlocked [+0x1AC] = 3 bila bit 0x8, HardMode_Unlocked [+0x1B0] = 1 bila bit 0..2.
   gow2: kata buka-kunci [0x832EC6CC] (disimpan ke profil: fn_83072646 [0x832EC6E0+0xA0] |= kata ini).
     fn_83071406(kata) menulis kata itu lalu menurunkan variabel HUD ([0x832CB1B8]):
       DifficultyBeaten +0x200 = 3/2/1/0 untuk bit 0x8/0x4/0x2/0x1 (fn_83014CBC: tamat di tingkat 0..3 -> bit 1<<n),
       Costume1/2 +0x1E4/+0x1E8 = bit 0xF, Costume3 +0x1EC = bit 0xC, Costume4/5 +0x1F0/+0x1F4 = bit 0x8,
       Costume6 +0x1F8 = bit 0x100, Costume7 +0x1FC = bit 0xC0.
     Bit 0x10/0x20/0x40/0x80 = peringkat Challenge of the Titans (fn_8306D668), bit 0x100 dari fn_8304F260. Pemeriksa syarat
     konten bonus fn_83015CD2 hanya memakai bit 0x1..0x8, 0x10..0x80 dan 0x100 -> 0x1FF mencakup kostum, tingkat kesulitan,
     challenge dan bonus. (Kode debug game sendiri di fn_8306E1C4/fn_8306F330 memanggil fn_83071406(0xFFFFFFFF).)
     ChallengeUnlocked +0x158 = jumlah challenge terbuka (fn_83070C2C/fn_8306E4EA, maks 7).
     Percobaan pertama yang salah (inventaris HUD +0x7C..0xA8 / +0x260..0x280) membuat game abort (00000105).
     Urns of Power (6): kepemilikan = bit 0x40000<<i di kata inventaris [0x832EC198+0x54] (fn_8304EE34 mengisi
       UrnStatus1..6 HUD +0x284..+0x298: 0 tidak punya, 1 punya, 2 aktif bila bit 2<<i di [0x832EC198+0x9D]).
       Mengaktifkan hanya bisa di Bonus Play: UrnsAvailable HUD +0x20C = [0x832EB054] (fn_83009256(1) saat Bonus Play
       dimulai, di-nol-kan saat game baru); fn_8304F996 (saat Bonus Play mulai dan saat menu status ditutup, fn_830573C2)
       menyalakan efek guci yang dimiliki+aktif hanya bila [0x832EB054]|[0x832EB078]. Saat Bonus Play mulai fn_8304FE98
       memuat inventaris tamat tingkat tertinggi dan menambah guci 0x400000/0x800000 bila kata buka-kunci bit 0x10/0x20.
       Cheat: inventaris |= 0xFC0000 (keenam guci dimiliki). [0x832EB054] tidak disentuh (mengubah mode permainan). */
/* ---- cheat unlimited_red_orb: red orb dijaga pada jumlah dari config.ini.
   gow1: u16 [0x812C2764+0x68]; penyetel fn_8103F638 membatasi ke 60000 (0xEA60); HUD PowerOrb_Count +0x1D0 menyalin
     nilai ini bila berbeda (fn_81016C24).
   gow2: u32 [0x832EC198+0x70]; penyetel fn_83052E62 membatasi ke 999999 (0xF423F); HUD PowerOrb_Count +0x238 menyalin
     nilai ini bila berbeda (fn_8301BF82). */
static void gow_red_orb_tick(int g, long n) {
    if (g == 1) { const uint32_t v = n > 60000 ? 60000 : (uint32_t)n; if (MEM[0x812C2764u + 0x68] != (v & 0xFF) || MEM[0x812C2764u + 0x69] != (v >> 8)) { MEM[0x812C2764u + 0x68] = v & 0xFF; MEM[0x812C2764u + 0x69] = v >> 8; } }
    else { const uint32_t v = n > 999999 ? 999999 : (uint32_t)n; if (LD32(0x832EC198u + 0x70) != v) ST32(0x832EC198u + 0x70, v); }
}
#ifdef __SWITCH__
long switch_config_red_orb(void);   /* switch_setup.c */
#else
static long switch_config_red_orb(void) { const char *e = getenv("GOW_RED_ORB"); return e ? atol(e) : -1; }
#endif
#ifdef __SWITCH__
int switch_config(const char *key);   /* switch_setup.c */
#else
static int switch_config(const char *key) { return getenv("GOW_UNLOCK_ALL") && !strcmp(key, "unlock_everything"); }
#endif
static void gow_unlock_tick(int g) {
    if (g == 1) {
        ST32(0x812C2EE8u, LD32(0x812C2EE8u) | 0x1Fu);
        const uint32_t hud = LD32(0x812A681Cu);
        if (guest_ptr_ok(hud)) { ST32(hud + 0x1AC, 3); ST32(hud + 0x1B0, 1); }
    } else {
        ST32(0x832EC6CCu, LD32(0x832EC6CCu) | 0x1FFu);
        ST32(0x832EC198u + 0x54, LD32(0x832EC198u + 0x54) | 0xFC0000u);   /* Urns of Power 1..6 dimiliki */
        const uint32_t hud = LD32(0x832CB1B8u);
        if (!guest_ptr_ok(hud)) return;
        ST32(hud + 0x200, 3);                                   /* DifficultyBeaten */
        for (uint32_t o = 0x1E4; o <= 0x1FC; o += 4) ST32(hud + o, 1);   /* Costume1..7 */
        if ((int32_t)LD32(hud + 0x158) < 7) ST32(hud + 0x158, 7);         /* ChallengeUnlocked */
    }
}
/* ---- cheat unlimited_jump. Dari log_lompat + kode:
   gow2: fn_8305C0EA (mulai lompat ganda) menulis Kratos+0x168 = 4 (di udara), +0x16C |= 0x1000000 dan +0x368 |= 4;
     kembali 0 saat mendarat. Pemicu fn_8305C248 menolak bila +0x368 bit 4 menyala.
   gow1: fn_8104B5DC (mulai lompat ganda) menulis +0x2C0 |= 0x18; +0x160 bita rendah 1 = di tanah, 4/8 = di udara.
     Pemicu fn_8104B862 menolak bila +0x2C0 bit 0x10 menyala.
   Saat tombol lompat (silang 0x4000) baru ditekan di udara, tanda "sudah lompat ganda" dihapus sebelum game membaca
   tombol itu, jadi lompat ganda tersedia lagi.
   Batas waktu: pemicu juga mensyaratkan kecepatan vertikal di antara dua batas (saat jatuh makin cepat, lompat ganda
   ditolak): gow2 fn_8305C248: [k+0xE4] < [[k+0x3AC]+0x80]*16 dan > [[k+0x3AC]+0x84]*16; gow1 fn_8104B862:
   [k+0xDC] < [[[k+0x2FC]+8]+0xCC]*16 dan > [[[k+0x2FC]+8]+0xD0]*16. Bila di luar, kecepatan vertikal diset ke tengah
   rentang itu (lompat ganda lalu menulis kecepatannya sendiri). */
static void gow_jump_window(uint32_t vy_addr, uint32_t p, uint32_t hi_off, uint32_t lo_off) {
    if (!guest_ptr_ok(p)) return;
    const float hi = ldf(p + hi_off) * 16.0f, lo = ldf(p + lo_off) * 16.0f, vy = ldf(vy_addr);
    if (!(lo < hi)) return;
    if (!(vy < hi && vy > lo)) stf(vy_addr, (lo + hi) * 0.5f);
}
static void gow_jump_tick(int g, uint32_t buttons) {
    static int on = -1; static uint32_t last;
    if (on < 0) { on = switch_config("unlimited_jump"); if (on) fprintf(stderr, "[cheat] unlimited_jump aktif\n"); }
    const int pressed = (buttons & 0x4000) && !(last & 0x4000); last = buttons;
    if (!on || !pressed) return;
    const uint32_t owner = LD32(g == 1 ? 0x812A6FA4u : 0x832CBAE4u);
    if (!guest_ptr_ok(owner)) return;
    const uint32_t k = LD32(owner + 4);
    if (!guest_ptr_ok(k)) return;
    if (g == 1) {
        const uint32_t st = LD32(k + 0x160) & 0xFF;
        if (!(st & 0xC)) return;   /* di udara: bit 4 atau 8, syarat pemicu */
        const uint32_t f = LD32(k + 0x2C0);
        if (f & 0x18u) ST32(k + 0x2C0, f & ~0x18u);
        const uint32_t t = LD32(k + 0x2FC);
        if (guest_ptr_ok(t)) gow_jump_window(k + 0xDC, LD32(t + 8), 0xCC, 0xD0);
        return;
    }
    if (!(LD32(k + 0x168) & 0xC)) return;   /* di udara: bit 4 (naik) atau 8 (jatuh), syarat pemicu */
    const uint32_t f16c = LD32(k + 0x16C), f368 = LD32(k + 0x368);
    if (f16c & 0x1000000u) ST32(k + 0x16C, f16c & ~0x1000000u);
    if (f368 & 4u) ST32(k + 0x368, f368 & ~4u);
    gow_jump_window(k + 0xE4, LD32(k + 0x3AC), 0x80, 0x84);
}
/* ---- log_lompat (diagnosa): data lompat ganda belum ditemukan dari kode (animasi lompat dipilih dari data gerak).
   Setiap pembacaan tombol, isi objek Kratos 0x1000 byte dibandingkan dengan pembacaan sebelumnya; selama 60 bacaan
   setelah tombol lompat (silang Vita 0x4000 = B Switch) ditekan, kata 32-bit yang berubah dan tampak seperti hitungan
   kecil (-64..64) atau bendera (beda 1-2 bit, bukan float) dicatat sebagai [lompat]. */
static void gow_jump_log(int g, uint32_t buttons) {
    static int on = -1;
    if (on < 0) { on = switch_config("log_lompat"); if (on) fprintf(stderr, "[lompat] pencatat aktif: lompat biasa, lompat ganda, lalu mendarat\n"); }
    if (!on) return;
    enum { SZ = 0x1000 };
    static uint32_t prev[SZ / 4], base; static int after = -1, presses, lines; static uint32_t last_btn;
    const uint32_t owner = LD32(g == 1 ? 0x812A6FA4u : 0x832CBAE4u);
    if (!guest_ptr_ok(owner)) return;
    const uint32_t k = LD32(owner + 4);
    if (!guest_ptr_ok(k) || !guest_ptr_ok(k + SZ)) return;
    const int pressed = (buttons & 0x4000) && !(last_btn & 0x4000); last_btn = buttons;
    if (pressed) { presses++; after = 0; lines = 0; fprintf(stderr, "[lompat] tekan #%d (objek 0x%08X)\n", presses, k); }
    if (k == base && after >= 0 && after < 60) {
        for (uint32_t i = 0; i < SZ / 4 && lines < 60; i++) {
            const uint32_t now = LD32(k + 4 * i), old = prev[i];
            if (now == old) continue;
            const int small = (int32_t)now >= -64 && (int32_t)now <= 64 && (int32_t)old >= -64 && (int32_t)old <= 64;
            const uint32_t x = now ^ old;
            const unsigned en = now >> 23 & 0xFF, eo = old >> 23 & 0xFF;
            const int floaty = (en > 0x60 && en < 0x90) || (eo > 0x60 && eo < 0x90);
            const int flag = __builtin_popcount(x) <= 2 && !floaty;
            if (small || flag) {
                fprintf(stderr, "[lompat] #%d +%d +0x%03X: 0x%08X -> 0x%08X\n", presses, after, 4 * i, old, now);
                lines++;
            }
        }
    }
    if (after >= 0 && ++after >= 60) after = -1;
    base = k;
    for (uint32_t i = 0; i < SZ / 4; i++) prev[i] = LD32(k + 4 * i);
}
static void gow_cheat_tick(void) {
    const int g = rt_program_id;
    if (g != 1 && g != 2) return;
    static int unlock = -1;
    if (unlock < 0) { unlock = switch_config("unlock_everything"); if (unlock) fprintf(stderr, "[cheat] unlock_everything aktif\n"); }
    if (unlock) {
        static unsigned n;
        if (!(n++ % 30)) gow_unlock_tick(g);   /* +-sekali per detik (pembacaan tombol tiap frame) */
    }
    static long orb = -2;
    if (orb == -2) { orb = switch_config_red_orb(); if (orb >= 0) fprintf(stderr, "[cheat] red orb tetap %ld\n", orb); }
    if (orb >= 0) gow_red_orb_tick(g, orb);
    static float hp, mp; static int loaded;
    if (!loaded) {
        loaded = 1; hp = switch_config_regen(0); mp = switch_config_regen(1);
        if (hp > 0 || mp > 0) fprintf(stderr, "[cheat] regen health %.1f%%, magic %.1f%% dari maksimum tiap 1 detik\n", hp, mp);
    }
    if (hp <= 0 && mp <= 0) return;
    static struct timespec last;
    struct timespec now; clock_gettime(CLOCK_MONOTONIC, &now);
    if (last.tv_sec && (now.tv_sec - last.tv_sec) * 1000000000LL + (now.tv_nsec - last.tv_nsec) < 1000000000LL) return;
    last = now;
    const uint32_t owner = LD32(g == 1 ? 0x812A6FA4u : 0x832CBAE4u);
    if (!guest_ptr_ok(owner)) return;
    const uint32_t kratos = LD32(owner + 4);
    if (!guest_ptr_ok(kratos)) return;
    const uint32_t h = kratos + (g == 1 ? 0x164u : 0x170u);
    if (hp > 0) {
        const float cur = ldf(h), max = ldf(h + 4);
        if (cur > 0 && max > 0 && cur < max) stf(h, cur + max * hp / 100.0f < max ? cur + max * hp / 100.0f : max);
    }
    uint32_t ma; float mmax;
    if (mp > 0 && ldf(h) > 0 && gow_magic_addr(g, &ma, &mmax) && mmax > 0) {
        const float cur = ldf(ma);
        if (cur >= 0 && cur < mmax) stf(ma, cur + mmax * mp / 100.0f < mmax ? cur + mmax * mp / 100.0f : mmax);
    }
}

/* dipanggil hle_sys.c setiap pembacaan tombol; mengembalikan tombol yang disembunyikan dari game */
uint32_t gow_video_skip_poll(uint32_t buttons) {
    gow_cheat_tick();
    if (rt_program_id == 1 || rt_program_id == 2) { gow_jump_log(rt_program_id, buttons); gow_jump_tick(rt_program_id, buttons); }
    static uint32_t prev;
    const uint32_t pressed = buttons & ~prev; prev = buttons;
    const int g = rt_program_id;
    if (g != 1 && g != 2) return 0;
    const uint32_t obj = movie_obj[g], bink = LD32(obj + 0xF4);
    if (!bink) return 0;
    if ((pressed & SKIP_BUTTON) && LD32(obj + 0xF8) == 0) {
        ST32(obj + 0xF8, 1);
        fprintf(stderr, "[video] dilewati pada frame %u/%u\n", guest_ptr_ok(bink) ? LD32(bink + 0xC) : 0, guest_ptr_ok(bink) ? LD32(bink + 0x8) : 0);
    }
    return SKIP_BUTTON;   /* START tidak diteruskan ke game selama film */
}

/* laporan berkala (dari hle_delay_report): laju frame Bink dibanding laju file, restart suara dan frame dilompati.
   Medan Bink (dari fungsi Bink di gow2): +0x8 jumlah frame, +0xC frame sekarang, +0x14/+0x18 laju (frame = [0x18]/[0x14] detik
   per hitungan fn_8317A5BC), +0x46C jumlah restart suara (fn_8317A6E2), +0x4C4 frame dilompati (fn_8317A5BC), +0x40 suara siap. */
void gow_bink_report(void) {
    const int g = rt_program_id;
    if (g != 1 && g != 2) return;
    static uint32_t last_bink, last_frame, last_restart, last_skip;
    static struct timespec last_t;
    struct timespec now; clock_gettime(CLOCK_MONOTONIC, &now);
    const uint32_t bink = LD32(bink_list[g]);
    if (!guest_ptr_ok(bink)) { last_bink = 0; return; }
    const uint32_t frame = LD32(bink + 0xC), total = LD32(bink + 0x8), num = LD32(bink + 0x14), den = LD32(bink + 0x18);
    const uint32_t restart = LD32(bink + 0x46C), skip = LD32(bink + 0x4C4), ready = LD32(bink + 0x40);
    /* trek suara pertama ([bink+0x154], BINKSND 0x180 byte): +0x3C dipakai BinkWait (fn_8317AD72) sebagai pengali waktu
       frame (>>16), +0x4C mode trek; RADSS ada di trek+0x58: +0x36 jeda, +0x50 posisi tulis, +0x54 indeks baca */
    const uint32_t trk = LD32(bink + 0x154);
    uint32_t speed = 0, mode = 0, pause = 0, wpos = 0, rbuf = 0;
    if (guest_ptr_ok(trk)) { speed = LD32(trk + 0x3C); mode = LD32(trk + 0x4C); pause = MEM[trk + 0x58 + 0x36]; wpos = LD32(trk + 0x58 + 0x50); rbuf = LD32(trk + 0x58 + 0x54); }
    if (bink == last_bink) {
        const double sec = (now.tv_sec - last_t.tv_sec) + (now.tv_nsec - last_t.tv_nsec) / 1e9;
        fprintf(stderr, "[video] frame %u/%u | laju file %.2f fps, berjalan %.2f fps | restart suara +%u, frame dilompati +%u, suara-siap=%u\n",
                frame, total, den ? (double)num / den : 0.0, sec > 0 ? (frame - last_frame) / sec : 0.0, restart - last_restart, skip - last_skip, ready);
        fprintf(stderr, "[video]   trek: pengali-waktu=0x%X mode=%u | RADSS jeda=%u tulis=%u baca-buffer=%u\n", speed, mode, pause, wpos, rbuf);
    } else fprintf(stderr, "[video] film baru: %u frame, laju %u/%u\n", total, num, den);
    last_bink = bink; last_frame = frame; last_restart = restart; last_skip = skip; last_t = now;
}
