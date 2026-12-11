/* switch_input.c — Joy-Con / Pro Controller -> tombol Vita (format fungsi ext, psp2common/ctrl.h).
   Sama dengan gow-collection-nx (platform/nx/host_input_nx.cpp): tombol menurut posisi, B (bawah) = CROSS,
   A = CIRCLE, X = TRIANGLE, Y = SQUARE, L/R = L1/R1 (0x400/0x800), ZL/ZR = L2/R2 (0x100/0x200), + = START,
   - = SELECT, klik stik = L3/R3. Game memakai L2/R2 lewat jalur PS TV (sceKernelIsPSVitaTV = 1, hle_gow.c).
   sceCtrlReadBufferPositive biasa (launcher) menerima L1/L2 dan R1/R2 digabung ke LTRIGGER/RTRIGGER (hle_sys.c).
   Stik: zona mati 20 dan posisi lingkaran -> persegi (stik Switch bulat, stik Vita mencapai sudut persegi; tanpa
   ini gerak diagonal lebih lambat). */
#include <switch.h>
#include <pthread.h>
#include <stdint.h>
#include <math.h>

typedef struct { uint32_t buttons; uint8_t lx, ly, rx, ry, touch; } HleInput;   /* sama dengan hle_sys.c */
extern HleInput hle_input_state;

static uint8_t ax(s32 v) { return (uint8_t)((v + 32768) >> 8); }
static uint8_t ay(s32 v) { return (uint8_t)(255 - ((v + 32768) >> 8)); }   /* libnx: atas positif; Vita: bawah positif */
static void deadzone(uint8_t *x, uint8_t *y, int dz) {
    const int dx = *x - 128, dy = *y - 128;
    if (dx * dx + dy * dy < dz * dz) *x = *y = 128;
}
static void circle_to_square(uint8_t *x, uint8_t *y) {
    const float dx = (*x - 128) / 127.f, dy = (*y - 128) / 127.f;
    float m = sqrtf(dx * dx + dy * dy); if (m > 1.f) m = 1.f;
    const float big = fabsf(dx) > fabsf(dy) ? fabsf(dx) : fabsf(dy);
    if (big < 1e-4f) return;
    const float k = m / big;
    float fx = 128.f + dx * k * 127.f, fy = 128.f + dy * k * 127.f;
    fx = fx < 0 ? 0 : fx > 255 ? 255 : fx; fy = fy < 0 ? 0 : fy > 255 ? 255 : fy;
    *x = (uint8_t)lroundf(fx); *y = (uint8_t)lroundf(fy);
}

void switch_input_poll(void) {
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    static PadState pad; static int ready;
    static const struct { u64 nx; uint32_t vita; } map[] = {
        { HidNpadButton_Minus, 0x0001 }, { HidNpadButton_StickL, 0x0002 }, { HidNpadButton_StickR, 0x0004 }, { HidNpadButton_Plus, 0x0008 },
        { HidNpadButton_Up, 0x0010 }, { HidNpadButton_Right, 0x0020 }, { HidNpadButton_Down, 0x0040 }, { HidNpadButton_Left, 0x0080 },
        { HidNpadButton_ZL, 0x0100 }, { HidNpadButton_ZR, 0x0200 }, { HidNpadButton_L, 0x0400 }, { HidNpadButton_R, 0x0800 },
        { HidNpadButton_X, 0x1000 }, { HidNpadButton_A, 0x2000 }, { HidNpadButton_B, 0x4000 }, { HidNpadButton_Y, 0x8000 } };
    pthread_mutex_lock(&lock);
    if (!ready) { padConfigureInput(1, HidNpadStyleSet_NpadStandard); padInitializeDefault(&pad); ready = 1; }
    padUpdate(&pad);
    const u64 held = padGetButtons(&pad);
    uint32_t b = 0;
    for (unsigned i = 0; i < sizeof map / sizeof *map; i++) if (held & map[i].nx) b |= map[i].vita;
    const HidAnalogStickState l = padGetStickPos(&pad, 0), r = padGetStickPos(&pad, 1);
    uint8_t lx = ax(l.x), ly = ay(l.y), rx = ax(r.x), ry = ay(r.y);
    deadzone(&lx, &ly, 20); deadzone(&rx, &ry, 20);
    circle_to_square(&lx, &ly); circle_to_square(&rx, &ry);
    hle_input_state.buttons = b;
    hle_input_state.lx = lx; hle_input_state.ly = ly; hle_input_state.rx = rx; hle_input_state.ry = ry;
    hle_input_state.touch = 0;
    pthread_mutex_unlock(&lock);
}
