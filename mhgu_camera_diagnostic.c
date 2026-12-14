// MHGU Camera Diagnostic - Forge plugin
// Camera-only diagnostic: captures the camera pointer and reports compatibility.
// It does not modify camera matrices, player state, weapons, attacks, or gameplay.
#include <stdbool.h>
#include <stdint.h>

typedef struct { uint16_t major, minor, patch; char name[64]; } ForgeInfo;
typedef struct { uint32_t words[6]; } ForgeHook;
typedef uintptr_t (*CameraFunction)(uintptr_t, uintptr_t);

#ifndef HOSTTEST
extern uintptr_t forge_mem_getMainTextAddr(void);
extern ForgeHook forge_hook_create(void *, void *, void *);
extern void forge_log(int, const char *, ...);
extern bool igCollapsingHeader_TreeNodeFlags(const char *, int);
extern void igTextUnformatted(const char *, const char *);
#else
extern uintptr_t forge_mem_getMainTextAddr(void);
extern ForgeHook forge_hook_create(void *, void *, void *);
extern void forge_log(int, const char *, ...);
#endif

// Offsets/signatures are inherited from the supplied v1.2 diagnostic source.
// They are build-specific and must be verified against the exact game executable.
enum { VIEW = 0x1c33c, CAMERA_ASPECT = 0x38, CAMERA_FAR = 0x30 };
static uintptr_t base, camera_ptr;
static bool attempted, compatible;
static int reason; // 0 waiting, 1 no base, 2 signature mismatch, 3 hook failed, 4 ready
static unsigned update_count;
static CameraFunction original_view;

static uint32_t word(uintptr_t p) { return *(const uint32_t *)p; }
static float real(uintptr_t p) { return *(const float *)p; }

static uintptr_t view_hook(uintptr_t out, uintptr_t cam)
{
    if (cam) {
        float aspect = real(cam + CAMERA_ASPECT);
        float far_plane = real(cam + CAMERA_FAR);
        if (aspect > 1.15f && aspect < 5.0f && far_plane >= 10000.0f)
            camera_ptr = cam;
    }
    return original_view(out, cam); // pass-through; no camera values are changed
}

static void setup(void)
{
    attempted = true;
    base = forge_mem_getMainTextAddr();
    if (!base) {
        reason = 1;
        forge_log(3, "[MHGU Camera] main text base unavailable");
        return;
    }

    uint32_t a = word(base + VIEW);
    uint32_t b = word(base + VIEW + 4);
    forge_log(3, "[MHGU Camera] VIEW probe @+0x%08lx: %08lx %08lx",
              (unsigned long)VIEW, (unsigned long)a, (unsigned long)b);

    // Fail closed: never hook if the executable signature is unexpected.
    if (a != 0xe92d4800 || b != 0xe281c040) {
        reason = 2;
        forge_log(3, "[MHGU Camera] VIEW signature mismatch; hook disabled");
        return;
    }

    (void)forge_hook_create((void *)(base + VIEW), view_hook, &original_view);
    compatible = (original_view != 0);
    reason = compatible ? 4 : 3;
    forge_log(3, "[MHGU Camera] %s", compatible ? "camera observer ready" : "hook creation failed");
}

void forge_onLoad(ForgeInfo *info)
{
    static const char name[] = "MHGU Camera Diagnostic";
    info->major = 2; info->minor = 0; info->patch = 0;
    for (unsigned i = 0; i < sizeof name; ++i) info->name[i] = name[i];
}

void forge_onInit(void)
{
    attempted = false;
    compatible = false;
    reason = 0;
    camera_ptr = 0;
    update_count = 0;
    forge_log(3, "[MHGU Camera] initialized; waiting for game frame");
}

#ifndef HOSTTEST
void forge_onUpdate(float dt)
{
    (void)dt;
    ++update_count;
    if (!attempted) setup();
}

void forge_onImGuiRender(void)
{
    if (!igCollapsingHeader_TreeNodeFlags("MHGU Camera Diagnostic##MHGUCamera", 0)) return;
    static const char *const status[] = {
        "STATUS: menunggu frame game",
        "STATUS: alamat teks game tidak terbaca",
        "STATUS: signature kamera berbeda; hook dinonaktifkan",
        "STATUS: hook kamera gagal dibuat",
        "STATUS: observer kamera aktif (pass-through)"
    };
    igTextUnformatted(status[reason], 0);
    igTextUnformatted(camera_ptr ? "Kamera terdeteksi" : "Kamera belum terdeteksi", 0);
}

void forge_onImGuiFreeRender(void) { }
#endif
