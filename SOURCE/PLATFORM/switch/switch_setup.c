/* switch_setup.c — persiapan sebelum runtime berjalan di Switch: jalur di kartu SD, log, romfs. */
#include <switch.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/stat.h>
#include <reent.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/iosupport.h>

#define BASE "sdmc:/switch/GodofWar-Switch"

static ClkrstSession ram_session;
static int ram_session_open = 0;
static ClkrstSession gpu_session;
static int gpu_session_open = 0;
static void close_all(void) {
    fflush(NULL);
    if (gpu_session_open) { clkrstCloseSession(&gpu_session); if (!ram_session_open) clkrstExit(); }   /* mengembalikan frekuensi GPU */
    if (ram_session_open) { clkrstCloseSession(&ram_session); clkrstExit(); }   /* mengembalikan frekuensi memori */
    romfsExit();
}

/* Keluar dari proses (dipanggil untuk semua jalur keluar game di Switch).
   Kembali ke hbloader dengan thread renderer/audio/guest masih jalan membuat thread itu masuk ke kode NRO yang sudah
   dilepas (crash); jadi berkas ditutup lalu proses dihentikan kernel (cara yang sama dipakai gow-collection-nx). */
void switch_hard_exit(int code) {
    static int once;
    if (__atomic_exchange_n(&once, 1, __ATOMIC_SEQ_CST)) for (;;) svcSleepThread(1000000000ll);
    fprintf(stderr, "[keluar] kode %d\n", code);
    close_all();
    fsdevUnmountAll();
    appletUnlockExit();
    svcExitProcess();
    for (;;) svcSleepThread(1000000000ll);
}
/* Program berikutnya (sceAppMgrLoadExec dari launcher): disimpan di berkas, dipakai sekali saat aplikasi dibuka lagi. */
void switch_set_next_program(const char *image) {
    FILE *f = fopen(BASE "/program_berikutnya.txt", "w");
    if (f) { fprintf(f, "%s\n", image); fclose(f); }
}
volatile int switch_menu_active;   /* switch_menu.c */
const char *switch_next_program(void) {
    static char buf[64];
    FILE *f = fopen(BASE "/program_berikutnya.txt", "r");
    if (!f) return NULL;
    const int ok = fgets(buf, sizeof buf, f) != NULL;
    fclose(f);
    remove(BASE "/program_berikutnya.txt");
    if (!ok) return NULL;
    buf[strcspn(buf, "\r\n ")] = 0;
    return buf[0] ? buf : NULL;
}

/* config.ini di folder aplikasi, satu "kunci=true|false" per baris, ditambah "resolution=1.5", dikelompokkan per
   kegunaan. 1/0 dan on/off dari berkas lama tetap dibaca. Berkas ditulis ulang bila belum ada, ada kunci yang
   kurang, atau masih memakai format atau susunan lama; nilai yang sudah diatur dipertahankan.
   Baris di berkas harus tetap lebih pendek dari penampung baris load_config (128). */
enum { DISPLAY, PERFORMANCE, CHEATS, DIAGNOSTICS, GROUP_COUNT };
static const char *const group_title[GROUP_COUNT] = { "DISPLAY", "PERFORMANCE", "CHEATS", "DIAGNOSTICS (biarkan false saat bermain biasa)" };
/* urutan tabel = urutan di berkas; entri satu kelompok harus berurutan */
static struct { const char *key; int value, group; const char *note; } config[] = {
    { "menu_awal", 1, DISPLAY, "true = menu pilih game (God of War / God of War II / launcher Vita) saat aplikasi dibuka" },
    { "fps_counter", 1, DISPLAY, "true = tampilkan FPS di kiri atas (angka hijau, kotak hitam)" },
    { "surface_sync", 0, DISPLAY, "true = salin hasil render ke memori game; hanya untuk resolution bulat" },
    { "zcull", 1, PERFORMANCE, "Vulkan: ZCULL (penolakan depth awal di GPU); false = kembali ke clear depth lewat transfer" },
    { "parallel", 1, PERFORMANCE, "game boleh mendahului renderer satu scene (tumpang tindih CPU dan GPU); matikan bila tampilan salah" },
    { "scene_stream", 1, PERFORMANCE, "kirim scene ke renderer bertahap tiap 96 draw (renderer mulai lebih awal); matikan bila tampilan salah" },
    { "async_pipeline", 1, PERFORMANCE, "Vulkan: kompilasi pipeline di latar (tanpa tersendat; objek baru bisa telat tampil beberapa frame)" },
    { "hash_hemat", 1, PERFORMANCE, "tekstur besar yang tidak berubah diperiksa tiap 4 frame saja; matikan bila ada tekstur yang salah tampil" },
    { "perf_report", 1, PERFORMANCE, "Vulkan: log [perf] tiap 600 frame (fps, draw, tunggu fence) + catat lonjakan > 70 ms" },
    { "unlimited_jump", 0, CHEATS, "true = lompat ganda bisa diulang terus di udara (God of War II; God of War belum)" },
    { "unlock_everything", 0, CHEATS, "true = buka semua yang terkunci (kostum, tingkat kesulitan, challenge, bonus)" },
    { "profil_pc", 0, DIAGNOSTICS, "sampel PC tiap 2 ms ([prof]); memperlambat game, hanya untuk analisis performa" },
    { "log_io", 0, DIAGNOSTICS, "catat pembukaan file (memperlambat loading)" },
    { "log_net", 0, DIAGNOSTICS, "catat panggilan jaringan" },
    { "log_lompat", 0, DIAGNOSTICS, "catat perubahan data Kratos saat tombol lompat (B) ditekan; untuk mencari data lompat ganda" },
};
#define CONFIG_COUNT (sizeof config / sizeof config[0])
#define RESOLUSI_MIN 1.0f
#define RESOLUSI_MAKS 5.0f
static float resolution = 1.5f;   /* pengali resolusi render, kelipatan 0,25 (seperti Vita3K) */

/* perbaikan tampilan yang selalu aktif dan tidak ada di config.ini */
int switch_config(const char *key) {
    if (!strcmp(key, "aim_fix") || !strcmp(key, "shadow_edge_fix")) return 1;
    for (unsigned i = 0; i < CONFIG_COUNT; i++)
        if (!strcmp(config[i].key, key)) return config[i].value;
    return 0;
}
float switch_config_resolution(void) { return resolution; }
/* cheat regen: persen dari health/magic maksimum yang ditambahkan tiap 1 detik; 0 = mati, 0.1 sampai 100.0 */
static float regen[2];
static const char *const regen_key[2] = { "regen_health", "regen_magic" };
float switch_config_regen(int magic) { return regen[magic != 0]; }
/* cheat unlimited_red_orb: false = mati (-1), angka = jumlah red orb yang dijaga (dibatasi maksimum game di hle_gow.c) */
static long red_orb = -1;
long switch_config_red_orb(void) { return red_orb; }

/* -1 = tidak dikenali */
static int parse_bool(const char *text) {
    if (!strcasecmp(text, "true") || !strcasecmp(text, "on") || !strcmp(text, "1")) return 1;
    if (!strcasecmp(text, "false") || !strcasecmp(text, "off") || !strcmp(text, "0")) return 0;
    return -1;
}

static void write_config(void) {
    FILE *f = fopen(BASE "/config.ini", "w");
    if (!f) return;
    fprintf(f, "# true = hidup, false = mati. Perubahan berlaku saat game dibuka lagi.\n");
    for (int group = 0; group < GROUP_COUNT; group++) {
        fprintf(f, "\n# ===== %s =====\n", group_title[group]);
        if (group == DISPLAY) {
            fprintf(f, "# resolusi render 1.0 sampai 5.0 (kelipatan 0.25); 1.0 = 960x544, makin besar makin berat\n");
            fprintf(f, "resolution=%.2f\n", resolution);
        }
        if (group == CHEATS) {
            fprintf(f, "# regen health / magic tiap 1 detik, dalam persen dari nilai maksimum: 0.1 sampai 100.0; 0.0 = mati\n");
            for (int i = 0; i < 2; i++) fprintf(f, "%s=%.1f\n", regen_key[i], regen[i]);
            fprintf(f, "# red orb tetap: false = mati, angka = jumlah red orb (maks God of War 60000, God of War II 999999)\n");
            if (red_orb < 0) fprintf(f, "unlimited_red_orb=false\n");
            else fprintf(f, "unlimited_red_orb=%ld\n", red_orb);
        }
        for (unsigned i = 0; i < CONFIG_COUNT; i++)
            if (config[i].group == group) fprintf(f, "# %s\n%s=%s\n", config[i].note, config[i].key, config[i].value ? "true" : "false");
    }
    fclose(f);
}

static void load_config(void) {
    unsigned char seen[CONFIG_COUNT] = { 0 };
    int seen_resolution = 0, old_format = 0, seen_regen[2] = { 0, 0 }, seen_orb = 0;
    FILE *f = fopen(BASE "/config.ini", "r");
    if (f) {
        char line[128], key[64], text[16];
        while (fgets(line, sizeof line, f)) {
            if (sscanf(line, " %63[a-z0-9_] = %15[A-Za-z0-9.,]", key, text) != 2) continue;
            if (!strcmp(key, regen_key[0]) || !strcmp(key, regen_key[1])) {
                const int k = !strcmp(key, regen_key[1]);
                for (char *p = text; *p; p++) if (*p == ',') *p = '.';
                char *end = text;
                float v = strtof(text, &end);
                seen_regen[k] = 1;
                if (end == text || *end || !(v == v) || v < 0) { fprintf(stderr, "[config] %s=%s tidak dikenali, memakai 0.0 (mati)\n", key, text); v = 0; }
                if (v > 0 && v < 0.1f) v = 0.1f;
                if (v > 100.0f) v = 100.0f;
                regen[k] = v;
                continue;
            }
            if (!strcmp(key, "unlimited_red_orb")) {
                seen_orb = 1;
                char *end = text;
                const long v = strtol(text, &end, 10);
                if (parse_bool(text) == 0 && strcmp(text, "0")) red_orb = -1;
                else if (end != text && !*end && v >= 0) red_orb = v > 999999 ? 999999 : v;
                else { fprintf(stderr, "[config] unlimited_red_orb=%s tidak dikenali, memakai false (mati)\n", text); red_orb = -1; }
                continue;
            }
            if (!strcmp(key, "resolution")) {
                for (char *p = text; *p; p++) if (*p == ',') *p = '.';
                char *end = text;
                float v = strtof(text, &end);
                seen_resolution = 1;
                if (end == text || *end || !(v == v)) { fprintf(stderr, "[config] resolution=%s tidak dikenali, memakai %.2f\n", text, resolution); continue; }
                if (v < RESOLUSI_MIN) v = RESOLUSI_MIN;
                if (v > RESOLUSI_MAKS) v = RESOLUSI_MAKS;
                resolution = (int)(v * 4.0f + 0.5f) / 4.0f;
                continue;
            }
            int known = 0;
            for (unsigned i = 0; i < CONFIG_COUNT; i++) {
                if (strcmp(config[i].key, key)) continue;
                const int value = parse_bool(text);
                seen[i] = 1; known = 1;
                if (value < 0) fprintf(stderr, "[config] %s=%s tidak dikenali, memakai bawaan\n", key, text);
                else config[i].value = value;
                if (!strcmp(text, "0") || !strcmp(text, "1")) old_format = 1;
            }
            if (!known) old_format = 1;   /* kunci tidak dikenal: berkas ditulis ulang tanpa baris itu */
        }
        fclose(f);
    }
    int incomplete = !seen_resolution || !seen_regen[0] || !seen_regen[1] || !seen_orb;
    for (unsigned i = 0; i < CONFIG_COUNT; i++) incomplete |= !seen[i];
    if (!f || incomplete || old_format) write_config();
    for (unsigned i = 0; i < CONFIG_COUNT; i++) fprintf(stderr, "[config] %s=%s\n", config[i].key, config[i].value ? "true" : "false");
    fprintf(stderr, "[config] resolution=%.2f\n", resolution);
    for (int i = 0; i < 2; i++) fprintf(stderr, "[config] %s=%.1f\n", regen_key[i], regen[i]);
    if (red_orb < 0) fprintf(stderr, "[config] unlimited_red_orb=false\n");
    else fprintf(stderr, "[config] unlimited_red_orb=%ld\n", red_orb);
}

/* Hanya memori (EMC) yang dinaikkan; CPU/GPU tetap. Sesi dibiarkan terbuka sampai proses selesai. */
static void ram_boost(void) {
    Result rc = clkrstInitialize();
    u32 before = 0, after = 0;
    if (R_SUCCEEDED(rc)) rc = clkrstOpenSession(&ram_session, PcvModuleId_EMC, 3);
    if (R_SUCCEEDED(rc)) {
        ram_session_open = 1;
        clkrstGetClockRate(&ram_session, &before);
        rc = clkrstSetClockRate(&ram_session, 1600000000u);
        clkrstGetClockRate(&ram_session, &after);
    }
    fprintf(stderr, "[clock] memori: hasil 0x%x, memori %u -> %u Hz\n", rc, before, after);
}

/* GPU naik GPU_STEP_NAIK tingkat dari frekuensi saat ini (handheld: 307,2 -> 384,0 -> 460,8 MHz; docked: 768 -> 844,8 -> 921,6). */
#define GPU_STEP_NAIK 2
static void gpu_step_up(void) {
    static const u32 steps[] = { 76800000u, 153600000u, 230400000u, 307200000u, 384000000u, 460800000u, 537600000u, 614400000u,
                                 691200000u, 768000000u, 844800000u, 921600000u, 998400000u, 1075200000u };
    Result rc = ram_session_open ? 0 : clkrstInitialize();
    u32 before = 0, target = 0, after = 0;
    if (R_SUCCEEDED(rc)) rc = clkrstOpenSession(&gpu_session, PcvModuleId_GPU, 3);
    if (R_SUCCEEDED(rc)) {
        gpu_session_open = 1;
        clkrstGetClockRate(&gpu_session, &before);
        for (unsigned i = 0, naik = 0; i < sizeof steps / sizeof steps[0]; i++)
            if (steps[i] > before + 1000000u && ++naik == GPU_STEP_NAIK) { target = steps[i]; break; }
        if (target) rc = clkrstSetClockRate(&gpu_session, target);
        clkrstGetClockRate(&gpu_session, &after);
    }
    fprintf(stderr, "[clock] GPU: hasil 0x%x, GPU %u -> %u Hz (target %u)\n", rc, before, after, target);
}

/* thread yang dipantau beban CPU-nya */
#define MAX_TRACKED 96   /* game ini membuat lebih dari 32 thread */
static struct { Handle handle; char name[32]; u64 ticks; } tracked[MAX_TRACKED];
static unsigned tracked_count = 0;
static Mutex tracked_lock;

static int thread_ticks(Handle handle, u64 *out) {
    if (R_SUCCEEDED(svcGetInfo(out, 25, handle, UINT64_MAX))) return 1;   /* ThreadTickCount, firmware 13+ */
    return R_SUCCEEDED(svcGetInfo(out, 0xF0000002, handle, UINT64_MAX));  /* firmware lebih lama */
}

static void track_thread(const char *role) {
    const Handle handle = threadGetCurHandle();
    mutexLock(&tracked_lock);
    unsigned i = 0;
    while (i < tracked_count && tracked[i].handle != handle) i++;
    if (i < MAX_TRACKED) {
        if (i == tracked_count) tracked_count++;
        tracked[i].handle = handle;
        snprintf(tracked[i].name, sizeof tracked[i].name, "%s", role);
        tracked[i].ticks = 0;
        thread_ticks(handle, &tracked[i].ticks);
    }
    mutexUnlock(&tracked_lock);
}

/* ---- kunci heap malloc/free: putar dulu, baru tidur ----
   Profil battle berat: thread game kehilangan ~30% waktunya di svcArbitrateLock <- rmutexLock <- _malloc_r/_free_r/_memalign_r,
   karena thread renderer (driver Vulkan) dan thread game berebut kunci heap newlib. Bagian yang dikunci hanya ratusan nanodetik,
   tetapi tidur lewat kernel lalu dibangunkan jauh lebih lama. Di sini kunci dicoba berulang dulu (tanpa kernel) dan baru jatuh
   ke rmutexLock biasa bila masih terkunci, jadi semantik (rekursif, pewarisan prioritas) tidak berubah. Menggantikan
   __malloc_lock/__malloc_unlock bawaan newlib. */
static RMutex heap_lock;
#define HEAP_SPIN 400
void __malloc_lock(struct _reent *r) {
    (void)r;
    for (int i = 0; i < HEAP_SPIN; i++) {
        if (rmutexTryLock(&heap_lock)) return;
        __asm__ volatile("yield" ::: "memory");
    }
    rmutexLock(&heap_lock);
}
void __malloc_unlock(struct _reent *r) { (void)r; rmutexUnlock(&heap_lock); }

/* ---- pengambil sampel PC (diagnostik, hanya bila profil_pc): thread mana memakai CPU di fungsi apa ----
   Sebuah thread latar menghentikan sebentar thread game / renderer tiap ~2 ms, membaca PC-nya, lalu melanjutkannya.
   Tiap 600 frame, PC dipetakan ke nama fungsi lewat romfs:/symbols.txt dan 12 teratas ditulis sebagai [prof]. */
void switch_setup(void);
#define PROF_SLOTS 5     /* nama thread berbeda yang dilacak */
#define PROF_THREADS 10  /* thread yang disampel tiap putaran (CThread ada beberapa) */
#define PROF_MAX 24000
static u64 prof_pc[PROF_SLOTS][PROF_MAX];
static u64 prof_caller[PROF_SLOTS][PROF_MAX][3];   /* alamat kembali: lr, lalu dua frame di atasnya (lewat frame pointer) */
static unsigned prof_n[PROF_SLOTS];
static char prof_name[PROF_SLOTS][32];
static Mutex prof_lock;
static int prof_failed = 0;
static Thread prof_thread_handle;

static volatile int stall_dumping;   /* penjaga macet sedang membaca thread */

static int prof_wanted(const char *name) {
    return !name[0] || !strcmp(name, "renderer") || !strcmp(name, "utama") || !strcmp(name, "FrameStepLoop");   /* "" = thread game tanpa nama */
}

static void prof_sampler(void *arg) {
    (void)arg;
    for (;;) {
        svcSleepThread(2000000ull);
        if (stall_dumping) continue;
        Handle handles[PROF_THREADS]; char names[PROF_THREADS][32]; int count = 0;
        mutexLock(&tracked_lock);
        for (int unnamed = 0; unnamed < 2; unnamed++)   /* yang bernama dulu: thread tanpa nama banyak dan bisa menghabiskan jatah */
            for (unsigned i = 0; i < tracked_count && count < PROF_THREADS; i++)
                if (prof_wanted(tracked[i].name) && !tracked[i].name[0] == unnamed) { handles[count] = tracked[i].handle; snprintf(names[count], 32, "%s", unnamed ? "tanpa-nama" : tracked[i].name); count++; }
        mutexUnlock(&tracked_lock);
        for (int k = 0; k < count; k++) {
            ThreadContext ctx;
            Result rc = svcSetThreadActivity(handles[k], ThreadActivity_Paused);
            if (R_SUCCEEDED(rc)) {
                rc = svcGetThreadContext3(&ctx, handles[k]);
                svcSetThreadActivity(handles[k], ThreadActivity_Runnable);
            }
            if (R_FAILED(rc)) { prof_failed = (int)rc ? (int)rc : 1; continue; }
            mutexLock(&prof_lock);
            int slot = -1;
            for (int j = 0; j < PROF_SLOTS; j++) if (prof_name[j][0] && !strcmp(prof_name[j], names[k])) slot = j;
            for (int j = 0; slot < 0 && j < PROF_SLOTS; j++) if (!prof_name[j][0]) { snprintf(prof_name[j], 32, "%s", names[k]); slot = j; }
            if (slot >= 0 && prof_n[slot] < PROF_MAX) {
                u64 *c = prof_caller[slot][prof_n[slot]];
                c[0] = ctx.lr; c[1] = c[2] = 0;
                u64 fp = ctx.fp, sp = ctx.sp;
                for (int d = 1; d < 3; d++) {   /* hanya ikuti frame pointer yang jelas berada di stack thread itu */
                    if (fp & 15 || fp < sp || fp - sp > 0x80000) break;
                    c[d] = ((u64 *)fp)[1];
                    const u64 up = ((u64 *)fp)[0];
                    if (up <= fp) break;
                    fp = up;
                }
                prof_pc[slot][prof_n[slot]++] = ctx.pc.x;
            }
            mutexUnlock(&prof_lock);
        }
    }
}

static struct prof_sym { u64 addr; const char *name; } *prof_syms;
static unsigned prof_nsyms;
static u64 prof_slide;
static int prof_syms_state = 0;   /* 0 belum dimuat, 1 siap, -1 gagal */

static void prof_load_symbols(void) {
    prof_syms_state = -1;
    FILE *f = fopen("romfs:/symbols.txt", "r");
    if (!f) return;
    fseek(f, 0, SEEK_END); long size = ftell(f); fseek(f, 0, SEEK_SET);
    char *text = malloc((size_t)size + 1);
    if (!text || fread(text, 1, (size_t)size, f) != (size_t)size) { fclose(f); free(text); return; }
    fclose(f);
    text[size] = 0;
    unsigned cap = 0; u64 anchor = 0;
    for (char *line = text; *line;) {
        char *next = strchr(line, '\n'); if (next) *next = 0;
        char *end; u64 v = strtoull(line, &end, 16);
        if (end != line && strlen(end) > 3) {
            if (prof_nsyms == cap) { cap = cap ? cap * 2 : 65536; prof_syms = realloc(prof_syms, cap * sizeof *prof_syms); if (!prof_syms) return; }
            prof_syms[prof_nsyms].addr = v; prof_syms[prof_nsyms].name = end + 3; prof_nsyms++;
            if (!strcmp(end + 3, "switch_setup")) anchor = v;
        }
        if (!next) break;
        line = next + 1;
    }
    if (!anchor) return;
    prof_slide = (u64)(uintptr_t)&switch_setup - anchor;
    prof_syms_state = 1;
}

static int prof_find(u64 pc) {   /* indeks simbol terakhir yang alamatnya <= pc, atau -1 */
    const u64 target = pc - prof_slide;
    unsigned lo = 0, hi = prof_nsyms;
    while (lo < hi) { unsigned mid = (lo + hi) / 2; if (prof_syms[mid].addr <= target) lo = mid + 1; else hi = mid; }
    return lo ? (int)lo - 1 : -1;
}

static void prof_report(void) {
    if (prof_failed) { static int said; if (!said) { said = 1; fprintf(stderr, "[prof] sampel PC tidak bisa dibaca (hasil 0x%x)\n", prof_failed); } return; }
    if (!prof_syms_state) prof_load_symbols();
    static u64 copy[PROF_MAX]; static unsigned *counts; static unsigned counts_cap;
    for (int slot = 0; slot < PROF_SLOTS; slot++) {
        char name[32]; unsigned n;
        mutexLock(&prof_lock);
        snprintf(name, sizeof name, "%s", prof_name[slot]); n = prof_n[slot];
        memcpy(copy, prof_pc[slot], n * sizeof(u64));
        static u64 caller_copy[PROF_MAX][3]; memcpy(caller_copy, prof_caller[slot], n * sizeof caller_copy[0]); prof_n[slot] = 0;
        mutexUnlock(&prof_lock);
        if (!name[0] || n < 50) continue;
        if (prof_syms_state < 0) { fprintf(stderr, "[prof] %s: %u sampel, symbols.txt tidak terbaca\n", name, n); continue; }
        if (counts_cap < prof_nsyms + 1) { free(counts); counts = calloc(prof_nsyms + 1, sizeof *counts); counts_cap = prof_nsyms + 1; }
        else memset(counts, 0, (prof_nsyms + 1) * sizeof *counts);
        for (unsigned i = 0; i < n; i++) { int k = prof_find(copy[i]); counts[k < 0 ? prof_nsyms : (unsigned)k]++; }
        char line[900]; int len = snprintf(line, sizeof line, "[prof] %s: %u sampel |", name, n);
        for (int top = 0; top < 12 && len < 780; top++) {
            unsigned best = 0;
            for (unsigned k = 1; k <= prof_nsyms; k++) if (counts[k] > counts[best]) best = k;
            if (!counts[best]) break;
            len += snprintf(line + len, sizeof line - len, " %.60s=%.1f%%", best == prof_nsyms ? "?" : prof_syms[best].name, 100.0 * counts[best] / n);
            counts[best] = 0;
        }
        fprintf(stderr, "%s\n", line);
        /* [prof-tunggu]: siapa yang memanggil fungsi tunggu (svc*Wait/Arbitrate/Sleep/SendSyncRequest), menurut rantai pemanggil.
           [prof-pemanggil]: siapa yang memanggil memmove/memcpy/memset/XXH3 (fungsi ujung: lr = pemanggil langsung).
           Termasuk renderer: perlu tahu siapa pemanggil svcSendSyncRequest di sana. */
        for (int pass = 0; pass < 2; pass++) {
            enum { MAXG = 192 };
            static struct { int a, b, c, k; unsigned cnt; } g[MAXG];
            int ng = 0;
            for (unsigned i = 0; i < n; i++) {
                int k = prof_find(copy[i]);
                if (k < 0) continue;
                const char *s = prof_syms[k].name;
                const int wanted = pass == 0
                    ? !strncmp(s, "svcWait", 7) || !strncmp(s, "svcArbitrateLock", 16) || !strncmp(s, "svcSleep", 8) || !strncmp(s, "svcSendSync", 11)
                    : !strcmp(s, "memmove") || !strcmp(s, "memcpy") || !strcmp(s, "memset") || !strncmp(s, "XXH3_", 5);
                if (!wanted) continue;
                int a = prof_find(caller_copy[i][0]), b = caller_copy[i][1] ? prof_find(caller_copy[i][1]) : -2, c = caller_copy[i][2] ? prof_find(caller_copy[i][2]) : -2;
                int j; for (j = 0; j < ng; j++) if (g[j].k == k && g[j].a == a && g[j].b == b && g[j].c == c) break;
                if (j == ng) { if (ng == MAXG) continue; g[ng].a = a; g[ng].b = b; g[ng].c = c; g[ng].k = k; g[ng].cnt = 0; ng++; }
                g[j].cnt++;
            }
            for (int top = 0; top < (pass ? 8 : 6); top++) {
                int best = -1; for (int j = 0; j < ng; j++) if (g[j].cnt && (best < 0 || g[j].cnt > g[best].cnt)) best = j;
                if (best < 0 || (pass && g[best].cnt * 200 < n)) break;   /* pemanggil memori di bawah 0,5% tidak ditulis */
#define PN(x) ((x) == -2 ? "-" : (x) < 0 ? "?" : prof_syms[x].name)
                if (pass == 0)
                    fprintf(stderr, "[prof-tunggu] %.12s %.1f%% %.28s <- %.40s <- %.40s <- %.40s\n", name, 100.0 * g[best].cnt / n, prof_syms[g[best].k].name, PN(g[best].a), PN(g[best].b), PN(g[best].c));
                else
                    fprintf(stderr, "[prof-pemanggil] %.12s %.1f%% %.28s <- %.110s <- %.110s <- %.110s\n", name, 100.0 * g[best].cnt / n, prof_syms[g[best].k].name, PN(g[best].a), PN(g[best].b), PN(g[best].c));
                g[best].cnt = 0;
            }
        }
    }
}

/* ---- penjaga macet (selalu hidup, hanya membaca satu penghitung per detik) ----
   Bila game tidak mengirim frame baru selama STALL_SECONDS, tulis posisi semua thread ke GodofWar-Switch.log sebagai [macet]:
   beban CPU selama 1 detik dan rantai pemanggil. Layar yang macet tetapi masih mengirim
   frame (mis. loading tidak selesai) tidak terdeteksi otomatis: tahan L3 + R3 (klik kedua stik) 3 detik.
   Alamat mentah ditulis lebih dulu (relatif terhadap switch_setup), baru nama fungsinya, karena pemuatan symbols.txt bisa ikut macet bila kunci heap yang tersangkut. */
#define STALL_SECONDS 10
#define STALL_DEPTH 16
static volatile u32 heartbeat;
static Thread stall_thread_handle;
void switch_heartbeat(void) { heartbeat++; }   /* dipanggil tiap frame game (frame_vulkan.cpp) */

void hle_dump_locks(void);   /* hle_kernel.c */
static void stall_dump(void) {
    static Handle handles[MAX_TRACKED];
    static char names[MAX_TRACKED][32];
    static u64 before[MAX_TRACKED], chain[MAX_TRACKED][STALL_DEPTH];
    static unsigned load[MAX_TRACKED];
    mutexLock(&tracked_lock);
    const unsigned count = tracked_count;
    for (unsigned i = 0; i < count; i++) { handles[i] = tracked[i].handle; snprintf(names[i], 32, "%s", tracked[i].name); }
    mutexUnlock(&tracked_lock);
    stall_dumping = 1;
    for (unsigned i = 0; i < count; i++) { before[i] = 0; thread_ticks(handles[i], &before[i]); }
    svcSleepThread(1000000000ull);
    for (unsigned i = 0; i < count; i++) {
        u64 now = 0;
        load[i] = thread_ticks(handles[i], &now) && now >= before[i] ? (unsigned)(armTicksToNs(now - before[i]) / 10000000ull) : 0;
        memset(chain[i], 0, sizeof chain[i]);
        ThreadContext ctx;
        if (R_FAILED(svcSetThreadActivity(handles[i], ThreadActivity_Paused))) continue;
        if (R_SUCCEEDED(svcGetThreadContext3(&ctx, handles[i]))) {   /* jangan menulis apa pun selama thread berhenti */
            chain[i][0] = ctx.pc.x; chain[i][1] = ctx.lr;
            u64 fp = ctx.fp, sp = ctx.sp;
            for (int d = 2; d < STALL_DEPTH; d++) {
                if (fp & 15 || fp < sp || fp - sp > 0x80000) break;
                chain[i][d] = ((u64 *)fp)[1];
                const u64 up = ((u64 *)fp)[0];
                if (up <= fp) break;
                fp = up;
            }
        }
        svcSetThreadActivity(handles[i], ThreadActivity_Runnable);
    }
    stall_dumping = 0;
    hle_dump_locks();
    for (unsigned i = 0; i < count; i++) {
        if (!chain[i][0]) { fprintf(stderr, "[macet] %u %s tidak bisa dibaca (sudah selesai?)\n", i, names[i][0] ? names[i] : "tanpa-nama"); continue; }
        fprintf(stderr, "[macet] %u %s cpu=%u%% alamat", i, names[i][0] ? names[i] : "tanpa-nama", load[i]);
        for (int d = 0; d < STALL_DEPTH && chain[i][d]; d++) fprintf(stderr, " %llx", (unsigned long long)(chain[i][d] - (u64)(uintptr_t)&switch_setup));
        fprintf(stderr, "\n");
    }
    if (!prof_syms_state) prof_load_symbols();
    if (prof_syms_state != 1) return;
    for (unsigned i = 0; i < count; i++) {
        if (!chain[i][0]) continue;
        fprintf(stderr, "[macet] %u %s:", i, names[i][0] ? names[i] : "tanpa-nama");
        for (int d = 0; d < STALL_DEPTH && chain[i][d]; d++) {
            const int k = prof_find(chain[i][d]);
            fprintf(stderr, " <- %.60s", k < 0 ? "?" : prof_syms[k].name);
        }
        fprintf(stderr, "\n");
    }
}

static void stall_watch(void *arg) {
    (void)arg;
    u32 last = 0; unsigned quiet = 0, dumps = 0, held = 0;
    PadState pad;
    int pad_ready = 0;
    for (;;) {
        svcSleepThread(1000000000ull);
        if (heartbeat) {   /* kombinasi tombol dibaca setelah game jalan (pad sudah disiapkan switch_input.c) */
            if (!pad_ready) { padInitializeDefault(&pad); pad_ready = 1; }
            padUpdate(&pad);
            const u64 both = HidNpadButton_StickL | HidNpadButton_StickR;
            held = (padGetButtons(&pad) & both) == both ? held + 1 : 0;
            if (held == 3) {
                fprintf(stderr, "[macet] diminta lewat L3+R3 (frame terakhir %u)\n", heartbeat);
                stall_dump();
                fprintf(stderr, "[macet] selesai\n");
            }
        }
        const u32 now = heartbeat;
        if (now != last) {
            if (quiet >= STALL_SECONDS) fprintf(stderr, "[macet] frame jalan lagi setelah %u detik\n", quiet);
            last = now; quiet = 0;
            continue;
        }
        if (switch_menu_active) continue;   /* menu awal sedang tampil */
        if (!now) {   /* belum ada frame sama sekali: setelah 30 detik tulis posisi thread sekali (layar hitam saat startup) */
            if (++quiet == 30) { fprintf(stderr, "[macet] belum ada frame setelah 30 detik\n"); stall_dump(); }
            continue;
        }
        if (++quiet != STALL_SECONDS || dumps >= 3) continue;
        dumps++;
        fprintf(stderr, "[macet] tidak ada frame baru selama %u detik (frame terakhir %u)\n", quiet, now);
        stall_dump();
    }
}

/* persen satu inti yang dipakai tiap thread sejak panggilan sebelumnya (yang di bawah 3% tidak ditulis) */
void switch_report_threads(u64 window_ns) {
    if (!window_ns) return;
    char text[512]; int length = 0; int readable = 0;
    mutexLock(&tracked_lock);
    for (unsigned i = 0; i < tracked_count; i++) {
        u64 now = 0;
        if (!thread_ticks(tracked[i].handle, &now) || now < tracked[i].ticks) continue;
        readable = 1;
        const unsigned percent = (unsigned)(armTicksToNs(now - tracked[i].ticks) * 100 / window_ns);
        tracked[i].ticks = now;
        if (percent >= 3 && length < (int)sizeof text - 48)
            length += snprintf(text + length, sizeof text - length, " %s=%u%%", tracked[i].name, percent);
    }
    mutexUnlock(&tracked_lock);
    fprintf(stderr, "[cpu]%s\n", !readable ? " tidak terbaca" : length ? text : " semua di bawah 3%");
    prof_report();
}

/* pthread libnx membuat thread yang hanya boleh berjalan di inti default proses. Izinkan inti 0-2 dan beri
   inti utama yang berbeda. Berkas satu_inti.txt di folder aplikasi mematikannya (untuk pembanding). */
void switch_spread_thread(const char *role, int preferred) {
    s32 core = -1, prio = -1; u64 mask = 0, allowed = 0;
    svcGetThreadCoreMask(&core, &mask, CUR_THREAD_HANDLE);
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    svcGetInfo(&allowed, InfoType_CoreMask, CUR_PROCESS_HANDLE, 0);
    const u32 wanted = (u32)(allowed & 0x7);
    const int off = access(BASE "/satu_inti.txt", F_OK) == 0;
    Result rc = 0;
    if (!off && (wanted & (1u << preferred))) rc = svcSetThreadCoreMask(CUR_THREAD_HANDLE, preferred, wanted);
    fprintf(stderr, "[inti] %s: semula inti %d mask 0x%llx prioritas %d; izin proses 0x%llx; %s inti %d, hasil 0x%x\n",
        role, core, (unsigned long long)mask, prio, (unsigned long long)allowed,
        off ? "tidak diubah, diminta" : "dipindah ke", preferred, rc);
    track_thread(role);
}

/* Penempatan thread guest GoW (diukur dari log [cpu] gow2 saat bermain, % satu inti):
     utama (inti 0) 42%, renderer Vulkan (inti 1) 54%, Render 48%, audio_out_thread (NGS) 47%, Particle Thread 10%.
   Sebelumnya semua thread guest ke inti 2: Render + audio_out_thread + Particle > 100% di satu inti -> antrean audio
   kehabisan (suara kresek) dan frame telat melewati vblank (20 fps). Sekarang:
     inti 0: utama + thread audio (prioritas lebih tinggi, kerjanya periodik dan ber-buffer)
     inti 1: renderer + Particle Thread
     inti 2: Render + FIOS/IO dan thread ringan lain.
   Mask tetap inti 0-2 sehingga kernel masih bisa memindahkan thread ke inti yang menganggur. */
#define GUEST_AUDIO_PRIO 0x2B   /* sama dengan mixer audio, di atas utama (0x2C) */
void switch_place_guest_thread(const char *name) {
    static const char *const audio[] = { "audio_out_thread", "SndStreamThread", "RADSS Thread", "Bink Snd" };
    int core = 2, audio_thread = 0;
    for (unsigned i = 0; i < sizeof audio / sizeof *audio; i++) if (!strcmp(name, audio[i])) audio_thread = 1;
    if (audio_thread) core = 0;
    else if (!strcmp(name, "Particle Thread")) core = 1;
    if (audio_thread) svcSetThreadPriority(CUR_THREAD_HANDLE, GUEST_AUDIO_PRIO);
    switch_spread_thread(name, core);
}

#ifdef SENRAN_VULKAN
u32 __nx_applet_type = AppletType_Application;   /* NVK memerlukan jenis aplikasi (syarat driver NVK) */
#endif


/* Perangkat "log:" — semua tulisan ke log lewat satu kunci.
   newlib memberi tiap thread FILE stderr sendiri (semuanya ke fd 2) tanpa kunci bersama; tulisan serentak ke sdmc
   saling menimpa posisi berkas: teks hilang dan celah berisi isi lama kartu SD (potongan "sampah" di log).
   freopen("log:") memasang perangkat ini di fd 2, jadi stderr semua thread melewati log_write. */
static int log_fd = -1;
static Mutex log_lock;
static int log_open(struct _reent *r, void *fs, const char *path, int flags, int mode) {
    (void)fs; (void)path; (void)flags; (void)mode;
    if (log_fd < 0) { r->_errno = EIO; return -1; }
    return 0;
}
static int log_close(struct _reent *r, void *fd) { (void)r; (void)fd; return 0; }
static ssize_t log_write(struct _reent *r, void *fd, const char *ptr, size_t len) {
    (void)r; (void)fd;
    mutexLock(&log_lock);
    size_t done = 0;
    while (done < len) { const ssize_t n = write(log_fd, ptr + done, len - done); if (n <= 0) break; done += (size_t)n; }
    mutexUnlock(&log_lock);
    return (ssize_t)len;
}
static const devoptab_t log_dev = { .name = "log", .structSize = sizeof(int), .open_r = log_open, .close_r = log_close, .write_r = log_write };
static void log_setup(int append) {
    /* tanpa_log.txt di folder aplikasi: stdout/stderr tidak diarahkan ke mana pun (untuk membuktikan layar hitam bukan
       karena log, lihat docs) */
    if (access(BASE "/tanpa_log.txt", F_OK) == 0) return;
    log_fd = open(BASE "/GodofWar-Switch.log", O_WRONLY | O_CREAT | (append ? O_APPEND : O_TRUNC), 0666);
    if (log_fd < 0) return;
    if (append) lseek(log_fd, 0, SEEK_END);
    AddDevice(&log_dev);
    if (freopen("log:", "w", stderr)) setvbuf(stderr, NULL, _IONBF, 0);
}

void switch_setup(void) {
    mkdir("sdmc:/switch", 0777); mkdir(BASE, 0777); mkdir(BASE "/cache", 0777); mkdir(BASE "/cache/data", 0777);
    mkdir(BASE "/savedata", 0777); mkdir(BASE "/addcont", 0777);
    /* shader dipindah dari cache/shaders ke shaders/ (sekali; isi lama dipakai lagi, tidak dikompilasi ulang) */
    {
        struct stat st;
        if (stat(BASE "/shaders", &st) != 0 && stat(BASE "/cache/shaders", &st) == 0) rename(BASE "/cache/shaders", BASE "/shaders");
        mkdir(BASE "/shaders", 0777);
    }
    log_setup(access(BASE "/program_berikutnya.txt", F_OK) == 0);   /* dibuka lagi setelah pilihan launcher: log lama tetap */
    romfsInit();
    atexit(close_all);
    setenv("SENRAN_GAME_ROOT", BASE "/PCSA00126", 1);   /* app0: — aset game + modul .elf */
    setenv("SENRAN_CACHE", BASE "/cache", 1);
    setenv("SENRAN_SHADERS", BASE "/shaders", 1);   /* shader + pipeline cache */
    setenv("SENRAN_DATA_ROOT", BASE "/cache/data", 1);   /* device lain (ux0: dst.) */
    setenv("SENRAN_SAVEDATA", BASE "/savedata", 1);
    setenv("SENRAN_ADDCONT", BASE "/addcont", 1);   /* GoW Collection tidak memakai DLC */
    setenv("SENRAN_ASSETS", "romfs:/", 1);
    track_thread("utama");
    load_config();
    if (R_SUCCEEDED(threadCreate(&stall_thread_handle, stall_watch, NULL, NULL, 0x8000, 0x2C, -2))) threadStart(&stall_thread_handle);
    if (switch_config("profil_pc") && R_SUCCEEDED(threadCreate(&prof_thread_handle, prof_sampler, NULL, NULL, 0x8000, 0x3B, -2))) threadStart(&prof_thread_handle);
    if (switch_config("log_io")) setenv("SENRAN_TRACE_IO", "1", 1);
    if (switch_config("log_net")) setenv("SENRAN_TRACE_NET", "1", 1);
#ifdef SENRAN_VULKAN
    setenv("NVK_I_WANT_A_BROKEN_VULKAN_DRIVER", "1", 1);   /* NVK Switch belum dinyatakan lulus uji kesesuaian */
#endif
    ram_boost();      /* selalu aktif, tanpa opsi config */
    gpu_step_up();
    u64 total = 0, used = 0;
    svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
    svcGetInfo(&used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0);
    fprintf(stderr, "[switch] memori total %llu MB, terpakai %llu MB, mode %s\n",
        (unsigned long long)(total >> 20), (unsigned long long)(used >> 20),
        appletGetAppletType() == AppletType_Application ? "aplikasi" : "applet (memori terbatas: jalankan lewat title takeover)");
}
