/*
 * Opt-in Direct3D 9 IDirect3DDevice9 failure & shader tracer for
 * y2kbox_gpu.dll.
 *
 * Activated only when C:\y2kbox_d3d9_trace.txt already exists on disk.
 * Records device resource creation, shader creation, state validation,
 * copy/StretchRect, and draw failures (plus first-seen shader model versions)
 * with strict per-hook rate limits so in-game rendering issues can be
 * diagnosed without flooding disk I/O.
 */

#include "y2kbox_d3d9_dev_trace.h"
#include "y2kbox_d3d9_trace.h"
#include <stdio.h>
#include <string.h>

#define Y2K_DEV_FAIL_CAP 64L
#define Y2K_DEV_SHADER_FAIL_CAP 128L
#define Y2K_DEV_SWVP_CAP 32L
#define Y2K_DEV_SEEN_VER_CAP 16
#define Y2K_DEV_SEEN_LIGHT_CAP 48

typedef struct {
    WORD Stream;
    WORD Offset;
    BYTE Type;
    BYTE Method;
    BYTE Usage;
    BYTE UsageIndex;
} Y2K_D3DVERTEXELEMENT9;

typedef char y2k_check_velem_size[(sizeof(Y2K_D3DVERTEXELEMENT9) == 8) ? 1 : -1];

typedef struct {
    DWORD Type;
    float Diffuse[4];
    float Specular[4];
    float Ambient[4];
    float Position[3];
    float Direction[3];
    float Range;
    float Falloff;
    float Attenuation0;
    float Attenuation1;
    float Attenuation2;
    float Theta;
    float Phi;
} Y2K_D3DLIGHT9;

typedef char y2k_check_light_size[(sizeof(Y2K_D3DLIGHT9) == 104) ? 1 : -1];

typedef HRESULT (WINAPI *PFN_Dev_Reset)(void *, Y2K_D3DPRESENT_PARAMETERS *);
typedef HRESULT (WINAPI *PFN_Dev_CreateTex)(
    void *, UINT, UINT, UINT, DWORD, UINT, UINT, void **, HANDLE *);
typedef HRESULT (WINAPI *PFN_Dev_CreateVolTex)(
    void *, UINT, UINT, UINT, UINT, DWORD, UINT, UINT, void **, HANDLE *);
typedef HRESULT (WINAPI *PFN_Dev_CreateCubeTex)(
    void *, UINT, UINT, DWORD, UINT, UINT, void **, HANDLE *);
typedef HRESULT (WINAPI *PFN_Dev_CreateVB)(
    void *, UINT, DWORD, DWORD, UINT, void **, HANDLE *);
typedef HRESULT (WINAPI *PFN_Dev_CreateIB)(
    void *, UINT, DWORD, UINT, UINT, void **, HANDLE *);
typedef HRESULT (WINAPI *PFN_Dev_CreateRT)(
    void *, UINT, UINT, UINT, UINT, DWORD, BOOL, void **, HANDLE *);
typedef HRESULT (WINAPI *PFN_Dev_CreateDS)(
    void *, UINT, UINT, UINT, UINT, DWORD, BOOL, void **, HANDLE *);
typedef HRESULT (WINAPI *PFN_Dev_UpdateSurf)(
    void *, void *, const RECT *, void *, const POINT *);
typedef HRESULT (WINAPI *PFN_Dev_UpdateTex)(void *, void *, void *);
typedef HRESULT (WINAPI *PFN_Dev_GetRTData)(void *, void *, void *);
typedef HRESULT (WINAPI *PFN_Dev_StretchRect)(
    void *, void *, const RECT *, void *, const RECT *, UINT);
typedef HRESULT (WINAPI *PFN_Dev_CreateOffscreen)(
    void *, UINT, UINT, UINT, UINT, void **, HANDLE *);
typedef HRESULT (WINAPI *PFN_Dev_SetRT)(void *, DWORD, void *);
typedef HRESULT (WINAPI *PFN_Dev_SetDS)(void *, void *);
typedef HRESULT (WINAPI *PFN_Dev_SetLight)(void *, DWORD, const Y2K_D3DLIGHT9 *);
typedef HRESULT (WINAPI *PFN_Dev_SetSWVP)(void *, BOOL);
typedef HRESULT (WINAPI *PFN_Dev_DrawPrim)(void *, UINT, UINT, UINT);
typedef HRESULT (WINAPI *PFN_Dev_DrawIdxPrim)(
    void *, UINT, INT, UINT, UINT, UINT, UINT);
typedef HRESULT (WINAPI *PFN_Dev_CreateVDecl)(void *, const void *, void **);
typedef HRESULT (WINAPI *PFN_Dev_CreateShader)(void *, const DWORD *, void **);

static void *g_orig_Reset = NULL;
static void *g_orig_CreateTex = NULL;
static void *g_orig_CreateVolTex = NULL;
static void *g_orig_CreateCubeTex = NULL;
static void *g_orig_CreateVB = NULL;
static void *g_orig_CreateIB = NULL;
static void *g_orig_CreateRT = NULL;
static void *g_orig_CreateDS = NULL;
static void *g_orig_UpdateSurf = NULL;
static void *g_orig_UpdateTex = NULL;
static void *g_orig_GetRTData = NULL;
static void *g_orig_StretchRect = NULL;
static void *g_orig_CreateOffscreen = NULL;
static void *g_orig_SetRT = NULL;
static void *g_orig_SetDS = NULL;
static void *g_orig_SetLight = NULL;
static void *g_orig_SetSWVP = NULL;
static void *g_orig_DrawPrim = NULL;
static void *g_orig_DrawIdxPrim = NULL;
static void *g_orig_CreateVDecl = NULL;
static void *g_orig_CreateVS = NULL;
static void *g_orig_CreatePS = NULL;

static volatile LONG g_cnt_CreateTex = 0;
static volatile LONG g_cnt_CreateVolTex = 0;
static volatile LONG g_cnt_CreateCubeTex = 0;
static volatile LONG g_cnt_CreateVB = 0;
static volatile LONG g_cnt_CreateIB = 0;
static volatile LONG g_cnt_CreateRT = 0;
static volatile LONG g_cnt_CreateDS = 0;
static volatile LONG g_cnt_UpdateSurf = 0;
static volatile LONG g_cnt_UpdateTex = 0;
static volatile LONG g_cnt_GetRTData = 0;
static volatile LONG g_cnt_StretchRect = 0;
static volatile LONG g_cnt_CreateOffscreen = 0;
static volatile LONG g_cnt_SetRT = 0;
static volatile LONG g_cnt_SetDS = 0;
static volatile LONG g_cnt_Validate = 0;
static volatile LONG g_cnt_SetSWVP = 0;
static volatile LONG g_cnt_DrawPrim = 0;
static volatile LONG g_cnt_DrawIdxPrim = 0;
static volatile LONG g_cnt_CreateVDecl = 0;
static volatile LONG g_cnt_CreateVS_fail = 0;
static volatile LONG g_cnt_CreatePS_fail = 0;

static volatile LONG g_seen_vs_ver[Y2K_DEV_SEEN_VER_CAP];
static volatile LONG g_cnt_SetLight_fail = 0;
static volatile LONG g_seen_ps_ver[Y2K_DEV_SEEN_VER_CAP];
static volatile LONG g_seen_light_sig[Y2K_DEV_SEEN_LIGHT_CAP];

static int y2kbox_record_seen_token(volatile LONG *table, int cap, DWORD tok)
{
    int i;
    LONG target = (LONG)tok;
    if (target == 0) {
        return 0;
    }
    for (i = 0; i < cap; i++) {
        LONG cur = InterlockedCompareExchange(&table[i], target, 0);
        if (cur == 0) {
            return 1;
        }
        if (cur == target) {
            return 0;
        }
    }
    return 0;
}

static int y2kbox_record_seen_version(volatile LONG *table, DWORD ver)
{
    return y2kbox_record_seen_token(table, Y2K_DEV_SEEN_VER_CAP, ver);
}

static DWORD y2kbox_fnv1a_dword(DWORD h, DWORD v)
{
    int b;
    for (b = 0; b < 4; b++) {
        h ^= (v >> (b * 8)) & 0xFFu;
        h *= 16777619u;
    }
    return h;
}

static DWORD y2kbox_float_bits(float f)
{
    DWORD bits = 0u;
    memcpy(&bits, &f, sizeof(bits));
    return bits;
}

static DWORD y2kbox_light_signature(const Y2K_D3DLIGHT9 *l)
{
    DWORD h = 2166136261u;
    h = y2kbox_fnv1a_dword(h, l->Type);
    h = y2kbox_fnv1a_dword(h, y2kbox_float_bits(l->Diffuse[0]));
    h = y2kbox_fnv1a_dword(h, y2kbox_float_bits(l->Diffuse[1]));
    h = y2kbox_fnv1a_dword(h, y2kbox_float_bits(l->Diffuse[2]));
    h = y2kbox_fnv1a_dword(h, y2kbox_float_bits(l->Range));
    h = y2kbox_fnv1a_dword(h, y2kbox_float_bits(l->Falloff));
    h = y2kbox_fnv1a_dword(h, y2kbox_float_bits(l->Attenuation0));
    h = y2kbox_fnv1a_dword(h, y2kbox_float_bits(l->Attenuation1));
    h = y2kbox_fnv1a_dword(h, y2kbox_float_bits(l->Attenuation2));
    h = y2kbox_fnv1a_dword(h, y2kbox_float_bits(l->Theta));
    h = y2kbox_fnv1a_dword(h, y2kbox_float_bits(l->Phi));
    return (h == 0u) ? 1u : h;
}

static unsigned y2kbox_shader_dwords(const DWORD *func)
{
    unsigned i;
    if (!func) {
        return 0;
    }
    for (i = 1; i < 4096u; i++) {
        if (func[i] == 0x0000FFFFu) {
            return i + 1u;
        }
    }
    return 4096u;
}

static HRESULT WINAPI hook_Dev_Reset(void *self, Y2K_D3DPRESENT_PARAMETERS *pp)
{
    PFN_Dev_Reset orig = (PFN_Dev_Reset)g_orig_Reset;
    HRESULT hr = orig ? orig(self, pp) : E_FAIL;
    char buf[320];
    if (pp) {
        snprintf(buf, sizeof(buf),
                 "Dev::Reset(%ux%u fmt=%u cnt=%u ms=%u/%lu swap=%u win=%d ds=%d/%u flg=0x%lX) -> 0x%08lX",
                 (unsigned)pp->BackBufferWidth, (unsigned)pp->BackBufferHeight,
                 (unsigned)pp->BackBufferFormat, (unsigned)pp->BackBufferCount,
                 (unsigned)pp->MultiSampleType, (unsigned long)pp->MultiSampleQuality,
                 (unsigned)pp->SwapEffect, (int)pp->Windowed,
                 (int)pp->EnableAutoDepthStencil, (unsigned)pp->AutoDepthStencilFormat,
                 (unsigned long)pp->Flags, (unsigned long)(DWORD)hr);
    } else {
        snprintf(buf, sizeof(buf), "Dev::Reset(pp=NULL) -> 0x%08lX", (unsigned long)(DWORD)hr);
    }
    y2kbox_d3d9_trace_write(buf);
    return hr;
}

static HRESULT WINAPI hook_Dev_CreateTex(
    void *self, UINT w, UINT h, UINT levels, DWORD usage, UINT fmt,
    UINT pool, void **tex, HANDLE *shared)
{
    PFN_Dev_CreateTex orig = (PFN_Dev_CreateTex)g_orig_CreateTex;
    HRESULT hr = orig ? orig(self, w, h, levels, usage, fmt, pool, tex, shared) : E_FAIL;
    if (FAILED(hr) && InterlockedIncrement(&g_cnt_CreateTex) <= Y2K_DEV_FAIL_CAP) {
        char buf[256];
        snprintf(buf, sizeof(buf),
                 "Dev::CreateTexture FAIL(%ux%u lv=%u usage=0x%lX fmt=%u pool=%u) -> 0x%08lX",
                 (unsigned)w, (unsigned)h, (unsigned)levels, (unsigned long)usage,
                 (unsigned)fmt, (unsigned)pool, (unsigned long)(DWORD)hr);
        y2kbox_d3d9_trace_write(buf);
    }
    return hr;
}

static HRESULT WINAPI hook_Dev_CreateVolTex(
    void *self, UINT w, UINT h, UINT d, UINT levels, DWORD usage, UINT fmt,
    UINT pool, void **tex, HANDLE *shared)
{
    PFN_Dev_CreateVolTex orig = (PFN_Dev_CreateVolTex)g_orig_CreateVolTex;
    HRESULT hr = orig ? orig(self, w, h, d, levels, usage, fmt, pool, tex, shared) : E_FAIL;
    if (FAILED(hr) && InterlockedIncrement(&g_cnt_CreateVolTex) <= Y2K_DEV_FAIL_CAP) {
        char buf[256];
        snprintf(buf, sizeof(buf),
                 "Dev::CreateVolumeTexture FAIL(%ux%ux%u lv=%u usage=0x%lX fmt=%u pool=%u) -> 0x%08lX",
                 (unsigned)w, (unsigned)h, (unsigned)d, (unsigned)levels,
                 (unsigned long)usage, (unsigned)fmt, (unsigned)pool, (unsigned long)(DWORD)hr);
        y2kbox_d3d9_trace_write(buf);
    }
    return hr;
}

static HRESULT WINAPI hook_Dev_CreateCubeTex(
    void *self, UINT edge, UINT levels, DWORD usage, UINT fmt,
    UINT pool, void **tex, HANDLE *shared)
{
    PFN_Dev_CreateCubeTex orig = (PFN_Dev_CreateCubeTex)g_orig_CreateCubeTex;
    HRESULT hr = orig ? orig(self, edge, levels, usage, fmt, pool, tex, shared) : E_FAIL;
    if (FAILED(hr) && InterlockedIncrement(&g_cnt_CreateCubeTex) <= Y2K_DEV_FAIL_CAP) {
        char buf[256];
        snprintf(buf, sizeof(buf),
                 "Dev::CreateCubeTexture FAIL(edge=%u lv=%u usage=0x%lX fmt=%u pool=%u) -> 0x%08lX",
                 (unsigned)edge, (unsigned)levels, (unsigned long)usage,
                 (unsigned)fmt, (unsigned)pool, (unsigned long)(DWORD)hr);
        y2kbox_d3d9_trace_write(buf);
    }
    return hr;
}

static HRESULT WINAPI hook_Dev_CreateVB(
    void *self, UINT len, DWORD usage, DWORD fvf, UINT pool, void **vb, HANDLE *shared)
{
    PFN_Dev_CreateVB orig = (PFN_Dev_CreateVB)g_orig_CreateVB;
    HRESULT hr = orig ? orig(self, len, usage, fvf, pool, vb, shared) : E_FAIL;
    if (FAILED(hr) && InterlockedIncrement(&g_cnt_CreateVB) <= Y2K_DEV_FAIL_CAP) {
        char buf[256];
        snprintf(buf, sizeof(buf),
                 "Dev::CreateVertexBuffer FAIL(len=%u usage=0x%lX fvf=0x%lX pool=%u) -> 0x%08lX",
                 (unsigned)len, (unsigned long)usage, (unsigned long)fvf,
                 (unsigned)pool, (unsigned long)(DWORD)hr);
        y2kbox_d3d9_trace_write(buf);
    }
    return hr;
}

static HRESULT WINAPI hook_Dev_CreateIB(
    void *self, UINT len, DWORD usage, UINT fmt, UINT pool, void **ib, HANDLE *shared)
{
    PFN_Dev_CreateIB orig = (PFN_Dev_CreateIB)g_orig_CreateIB;
    HRESULT hr = orig ? orig(self, len, usage, fmt, pool, ib, shared) : E_FAIL;
    if (FAILED(hr) && InterlockedIncrement(&g_cnt_CreateIB) <= Y2K_DEV_FAIL_CAP) {
        char buf[256];
        snprintf(buf, sizeof(buf),
                 "Dev::CreateIndexBuffer FAIL(len=%u usage=0x%lX fmt=%u pool=%u) -> 0x%08lX",
                 (unsigned)len, (unsigned long)usage, (unsigned)fmt,
                 (unsigned)pool, (unsigned long)(DWORD)hr);
        y2kbox_d3d9_trace_write(buf);
    }
    return hr;
}

static HRESULT WINAPI hook_Dev_CreateRT(
    void *self, UINT w, UINT h, UINT fmt, UINT ms, DWORD msq,
    BOOL lockable, void **surf, HANDLE *shared)
{
    PFN_Dev_CreateRT orig = (PFN_Dev_CreateRT)g_orig_CreateRT;
    HRESULT hr = orig ? orig(self, w, h, fmt, ms, msq, lockable, surf, shared) : E_FAIL;
    if (FAILED(hr) && InterlockedIncrement(&g_cnt_CreateRT) <= Y2K_DEV_FAIL_CAP) {
        char buf[256];
        snprintf(buf, sizeof(buf),
                 "Dev::CreateRenderTarget FAIL(%ux%u fmt=%u ms=%u/%lu lock=%d) -> 0x%08lX",
                 (unsigned)w, (unsigned)h, (unsigned)fmt, (unsigned)ms,
                 (unsigned long)msq, (int)lockable, (unsigned long)(DWORD)hr);
        y2kbox_d3d9_trace_write(buf);
    }
    return hr;
}

static HRESULT WINAPI hook_Dev_CreateDS(
    void *self, UINT w, UINT h, UINT fmt, UINT ms, DWORD msq,
    BOOL discard, void **surf, HANDLE *shared)
{
    PFN_Dev_CreateDS orig = (PFN_Dev_CreateDS)g_orig_CreateDS;
    HRESULT hr = orig ? orig(self, w, h, fmt, ms, msq, discard, surf, shared) : E_FAIL;
    if (FAILED(hr) && InterlockedIncrement(&g_cnt_CreateDS) <= Y2K_DEV_FAIL_CAP) {
        char buf[256];
        snprintf(buf, sizeof(buf),
                 "Dev::CreateDepthStencilSurface FAIL(%ux%u fmt=%u ms=%u/%lu disc=%d) -> 0x%08lX",
                 (unsigned)w, (unsigned)h, (unsigned)fmt, (unsigned)ms,
                 (unsigned long)msq, (int)discard, (unsigned long)(DWORD)hr);
        y2kbox_d3d9_trace_write(buf);
    }
    return hr;
}

static HRESULT WINAPI hook_Dev_UpdateSurf(
    void *self, void *src, const RECT *src_rect, void *dst, const POINT *dst_pt)
{
    PFN_Dev_UpdateSurf orig = (PFN_Dev_UpdateSurf)g_orig_UpdateSurf;
    HRESULT hr = orig ? orig(self, src, src_rect, dst, dst_pt) : E_FAIL;
    if (FAILED(hr) && InterlockedIncrement(&g_cnt_UpdateSurf) <= Y2K_DEV_FAIL_CAP) {
        char buf[192];
        snprintf(buf, sizeof(buf),
                 "Dev::UpdateSurface FAIL(src=%p dst=%p rect=%d pt=%d) -> 0x%08lX",
                 src, dst, src_rect ? 1 : 0, dst_pt ? 1 : 0, (unsigned long)(DWORD)hr);
        y2kbox_d3d9_trace_write(buf);
    }
    return hr;
}

static HRESULT WINAPI hook_Dev_UpdateTex(void *self, void *src, void *dst)
{
    PFN_Dev_UpdateTex orig = (PFN_Dev_UpdateTex)g_orig_UpdateTex;
    HRESULT hr = orig ? orig(self, src, dst) : E_FAIL;
    if (FAILED(hr) && InterlockedIncrement(&g_cnt_UpdateTex) <= Y2K_DEV_FAIL_CAP) {
        char buf[160];
        snprintf(buf, sizeof(buf),
                 "Dev::UpdateTexture FAIL(src=%p dst=%p) -> 0x%08lX",
                 src, dst, (unsigned long)(DWORD)hr);
        y2kbox_d3d9_trace_write(buf);
    }
    return hr;
}

static HRESULT WINAPI hook_Dev_GetRTData(void *self, void *rt, void *dst)
{
    PFN_Dev_GetRTData orig = (PFN_Dev_GetRTData)g_orig_GetRTData;
    HRESULT hr = orig ? orig(self, rt, dst) : E_FAIL;
    if (FAILED(hr) && InterlockedIncrement(&g_cnt_GetRTData) <= Y2K_DEV_FAIL_CAP) {
        char buf[160];
        snprintf(buf, sizeof(buf),
                 "Dev::GetRenderTargetData FAIL(rt=%p dst=%p) -> 0x%08lX",
                 rt, dst, (unsigned long)(DWORD)hr);
        y2kbox_d3d9_trace_write(buf);
    }
    return hr;
}

static HRESULT WINAPI hook_Dev_StretchRect(
    void *self, void *src, const RECT *src_rect, void *dst,
    const RECT *dst_rect, UINT filter)
{
    PFN_Dev_StretchRect orig = (PFN_Dev_StretchRect)g_orig_StretchRect;
    HRESULT hr = orig ? orig(self, src, src_rect, dst, dst_rect, filter) : E_FAIL;
    if (FAILED(hr) && InterlockedIncrement(&g_cnt_StretchRect) <= Y2K_DEV_FAIL_CAP) {
        char buf[256];
        if (src_rect && dst_rect) {
            snprintf(buf, sizeof(buf),
                     "Dev::StretchRect FAIL(s=(%ld,%ld,%ld,%ld) d=(%ld,%ld,%ld,%ld) flt=%u) -> 0x%08lX",
                     (long)src_rect->left, (long)src_rect->top,
                     (long)src_rect->right, (long)src_rect->bottom,
                     (long)dst_rect->left, (long)dst_rect->top,
                     (long)dst_rect->right, (long)dst_rect->bottom,
                     (unsigned)filter, (unsigned long)(DWORD)hr);
        } else {
            snprintf(buf, sizeof(buf),
                     "Dev::StretchRect FAIL(srect=%d drect=%d flt=%u) -> 0x%08lX",
                     src_rect ? 1 : 0, dst_rect ? 1 : 0,
                     (unsigned)filter, (unsigned long)(DWORD)hr);
        }
        y2kbox_d3d9_trace_write(buf);
    }
    return hr;
}

static HRESULT WINAPI hook_Dev_CreateOffscreen(
    void *self, UINT w, UINT h, UINT fmt, UINT pool, void **surf, HANDLE *shared)
{
    PFN_Dev_CreateOffscreen orig = (PFN_Dev_CreateOffscreen)g_orig_CreateOffscreen;
    HRESULT hr = orig ? orig(self, w, h, fmt, pool, surf, shared) : E_FAIL;
    if (FAILED(hr) && InterlockedIncrement(&g_cnt_CreateOffscreen) <= Y2K_DEV_FAIL_CAP) {
        char buf[224];
        snprintf(buf, sizeof(buf),
                 "Dev::CreateOffscreenPlainSurface FAIL(%ux%u fmt=%u pool=%u) -> 0x%08lX",
                 (unsigned)w, (unsigned)h, (unsigned)fmt, (unsigned)pool, (unsigned long)(DWORD)hr);
        y2kbox_d3d9_trace_write(buf);
    }
    return hr;
}

static HRESULT WINAPI hook_Dev_SetRT(void *self, DWORD idx, void *surf)
{
    PFN_Dev_SetRT orig = (PFN_Dev_SetRT)g_orig_SetRT;
    HRESULT hr = orig ? orig(self, idx, surf) : E_FAIL;
    if (FAILED(hr) && InterlockedIncrement(&g_cnt_SetRT) <= Y2K_DEV_FAIL_CAP) {
        char buf[160];
        snprintf(buf, sizeof(buf),
                 "Dev::SetRenderTarget FAIL(idx=%lu surf=%p) -> 0x%08lX",
                 (unsigned long)idx, surf, (unsigned long)(DWORD)hr);
        y2kbox_d3d9_trace_write(buf);
    }
    return hr;
}

static HRESULT WINAPI hook_Dev_SetDS(void *self, void *surf)
{
    PFN_Dev_SetDS orig = (PFN_Dev_SetDS)g_orig_SetDS;
    HRESULT hr = orig ? orig(self, surf) : E_FAIL;
    if (FAILED(hr) && InterlockedIncrement(&g_cnt_SetDS) <= Y2K_DEV_FAIL_CAP) {
        char buf[160];
        snprintf(buf, sizeof(buf),
                 "Dev::SetDepthStencilSurface FAIL(surf=%p) -> 0x%08lX",
                 surf, (unsigned long)(DWORD)hr);
        y2kbox_d3d9_trace_write(buf);
    }
    return hr;
}

void y2kbox_d3d9_trace_log_validate(
    HRESULT orig_hr, HRESULT final_hr, const DWORD *num_passes)
{
    if (!y2kbox_d3d9_trace_enabled()) {
        return;
    }
    if (FAILED(orig_hr) && InterlockedIncrement(&g_cnt_Validate) <= Y2K_DEV_FAIL_CAP) {
        char buf[160];
        if (SUCCEEDED(final_hr)) {
            snprintf(buf, sizeof(buf),
                     "Dev::ValidateDevice SHIM(orig=0x%08lX -> 0x%08lX passes=%lu)",
                     (unsigned long)(DWORD)orig_hr,
                     (unsigned long)(DWORD)final_hr,
                     num_passes ? (unsigned long)*num_passes : 0ul);
        } else {
            snprintf(buf, sizeof(buf),
                     "Dev::ValidateDevice FAIL(passes=%lu) -> 0x%08lX",
                     num_passes ? (unsigned long)*num_passes : 0ul,
                     (unsigned long)(DWORD)final_hr);
        }
        y2kbox_d3d9_trace_write(buf);
    }
}

static HRESULT WINAPI hook_Dev_SetLight(
    void *self, DWORD index, const Y2K_D3DLIGHT9 *light)
{
    PFN_Dev_SetLight orig = (PFN_Dev_SetLight)g_orig_SetLight;
    HRESULT hr = orig ? orig(self, index, light) : E_FAIL;
    int should_log = 0;

    if (FAILED(hr)) {
        if (InterlockedIncrement(&g_cnt_SetLight_fail) <= Y2K_DEV_FAIL_CAP) {
            should_log = 1;
        }
    } else if (light) {
        DWORD sig = y2kbox_light_signature(light);
        if (y2kbox_record_seen_token(g_seen_light_sig, Y2K_DEV_SEEN_LIGHT_CAP,
                                     sig)) {
            should_log = 1;
        }
    }

    if (should_log) {
        char buf[512];
        if (light) {
            snprintf(buf, sizeof(buf),
                     "Dev::SetLight(idx=%lu type=%lu diff=%.5g,%.5g,%.5g "
                     "spec=%.5g,%.5g,%.5g amb=%.5g,%.5g,%.5g "
                     "pos=%.5g,%.5g,%.5g dir=%.5g,%.5g,%.5g "
                     "range=%.7g falloff=%.7g att=%.7g,%.7g,%.7g "
                     "theta=%.7g phi=%.7g) -> 0x%08lX",
                     (unsigned long)index, (unsigned long)light->Type,
                     (double)light->Diffuse[0], (double)light->Diffuse[1],
                     (double)light->Diffuse[2], (double)light->Specular[0],
                     (double)light->Specular[1], (double)light->Specular[2],
                     (double)light->Ambient[0], (double)light->Ambient[1],
                     (double)light->Ambient[2], (double)light->Position[0],
                     (double)light->Position[1], (double)light->Position[2],
                     (double)light->Direction[0], (double)light->Direction[1],
                     (double)light->Direction[2], (double)light->Range,
                     (double)light->Falloff, (double)light->Attenuation0,
                     (double)light->Attenuation1, (double)light->Attenuation2,
                     (double)light->Theta, (double)light->Phi,
                     (unsigned long)(DWORD)hr);
        } else {
            snprintf(buf, sizeof(buf),
                     "Dev::SetLight(idx=%lu light=NULL) -> 0x%08lX",
                     (unsigned long)index, (unsigned long)(DWORD)hr);
        }
        y2kbox_d3d9_trace_write(buf);
    }
    return hr;
}

static HRESULT WINAPI hook_Dev_SetSWVP(void *self, BOOL sw)
{
    PFN_Dev_SetSWVP orig = (PFN_Dev_SetSWVP)g_orig_SetSWVP;
    HRESULT hr = orig ? orig(self, sw) : E_FAIL;
    if (InterlockedIncrement(&g_cnt_SetSWVP) <= Y2K_DEV_SWVP_CAP) {
        char buf[160];
        snprintf(buf, sizeof(buf),
                 "Dev::SetSoftwareVertexProcessing(sw=%d) -> 0x%08lX",
                 (int)sw, (unsigned long)(DWORD)hr);
        y2kbox_d3d9_trace_write(buf);
    }
    return hr;
}

static HRESULT WINAPI hook_Dev_DrawPrim(
    void *self, UINT prim_type, UINT start_vtx, UINT prim_cnt)
{
    PFN_Dev_DrawPrim orig = (PFN_Dev_DrawPrim)g_orig_DrawPrim;
    HRESULT hr = orig ? orig(self, prim_type, start_vtx, prim_cnt) : E_FAIL;
    if (FAILED(hr) && InterlockedIncrement(&g_cnt_DrawPrim) <= Y2K_DEV_FAIL_CAP) {
        char buf[192];
        snprintf(buf, sizeof(buf),
                 "Dev::DrawPrimitive FAIL(type=%u start=%u cnt=%u) -> 0x%08lX",
                 (unsigned)prim_type, (unsigned)start_vtx, (unsigned)prim_cnt,
                 (unsigned long)(DWORD)hr);
        y2kbox_d3d9_trace_write(buf);
    }
    return hr;
}

static HRESULT WINAPI hook_Dev_DrawIdxPrim(
    void *self, UINT prim_type, INT base_vtx, UINT min_idx, UINT num_verts,
    UINT start_idx, UINT prim_cnt)
{
    PFN_Dev_DrawIdxPrim orig = (PFN_Dev_DrawIdxPrim)g_orig_DrawIdxPrim;
    HRESULT hr = orig ? orig(self, prim_type, base_vtx, min_idx, num_verts,
                             start_idx, prim_cnt) : E_FAIL;
    if (FAILED(hr) && InterlockedIncrement(&g_cnt_DrawIdxPrim) <= Y2K_DEV_FAIL_CAP) {
        char buf[224];
        snprintf(buf, sizeof(buf),
                 "Dev::DrawIndexedPrimitive FAIL(type=%u base=%d min=%u nv=%u si=%u cnt=%u) -> 0x%08lX",
                 (unsigned)prim_type, (int)base_vtx, (unsigned)min_idx,
                 (unsigned)num_verts, (unsigned)start_idx, (unsigned)prim_cnt,
                 (unsigned long)(DWORD)hr);
        y2kbox_d3d9_trace_write(buf);
    }
    return hr;
}

static HRESULT WINAPI hook_Dev_CreateVDecl(
    void *self, const void *elems, void **out_decl)
{
    PFN_Dev_CreateVDecl orig = (PFN_Dev_CreateVDecl)g_orig_CreateVDecl;
    HRESULT hr = orig ? orig(self, elems, out_decl) : E_FAIL;
    if (FAILED(hr) && InterlockedIncrement(&g_cnt_CreateVDecl) <= Y2K_DEV_FAIL_CAP) {
        char buf[384];
        const Y2K_D3DVERTEXELEMENT9 *ve = (const Y2K_D3DVERTEXELEMENT9 *)elems;
        unsigned count = 0;
        int pos;
        if (ve) {
            while (count < 64u && ve[count].Stream != 0xFFu) {
                count++;
            }
        }
        pos = snprintf(buf, sizeof(buf),
                       "Dev::CreateVertexDeclaration FAIL(cnt=%u) -> 0x%08lX",
                       count, (unsigned long)(DWORD)hr);
        if (ve && pos > 0 && (size_t)pos < sizeof(buf)) {
            unsigned i;
            unsigned show = count < 6u ? count : 6u;
            for (i = 0; i < show && (size_t)pos < sizeof(buf) - 1; i++) {
                int added = snprintf(buf + pos, sizeof(buf) - (size_t)pos,
                                     " [%u:%u:t%u:m%u:u%u.%u]",
                                     (unsigned)ve[i].Stream, (unsigned)ve[i].Offset,
                                     (unsigned)ve[i].Type, (unsigned)ve[i].Method,
                                     (unsigned)ve[i].Usage, (unsigned)ve[i].UsageIndex);
                if (added <= 0) {
                    break;
                }
                pos += added;
            }
        }
        y2kbox_d3d9_trace_write(buf);
    }
    return hr;
}

static HRESULT WINAPI hook_Dev_CreateVS(
    void *self, const DWORD *func, void **out_vs)
{
    PFN_Dev_CreateShader orig = (PFN_Dev_CreateShader)g_orig_CreateVS;
    HRESULT hr = orig ? orig(self, func, out_vs) : E_FAIL;
    DWORD ver = func ? func[0] : 0u;
    if (FAILED(hr)) {
        if (InterlockedIncrement(&g_cnt_CreateVS_fail) <= Y2K_DEV_SHADER_FAIL_CAP) {
            unsigned dwords = y2kbox_shader_dwords(func);
            DWORD tok1 = (func && dwords > 1u) ? func[1] : 0u;
            DWORD tok2 = (func && dwords > 2u) ? func[2] : 0u;
            char buf[224];
            snprintf(buf, sizeof(buf),
                     "Dev::CreateVertexShader FAIL(ver=0x%08lX dw=%u t1=0x%08lX t2=0x%08lX) -> 0x%08lX",
                     (unsigned long)ver, dwords, (unsigned long)tok1,
                     (unsigned long)tok2, (unsigned long)(DWORD)hr);
            y2kbox_d3d9_trace_write(buf);
        }
    } else if (y2kbox_record_seen_version(g_seen_vs_ver, ver)) {
        unsigned dwords = y2kbox_shader_dwords(func);
        char buf[160];
        snprintf(buf, sizeof(buf),
                 "Dev::CreateVertexShader OK first(ver=0x%08lX dw=%u)",
                 (unsigned long)ver, dwords);
        y2kbox_d3d9_trace_write(buf);
    }
    return hr;
}

static HRESULT WINAPI hook_Dev_CreatePS(
    void *self, const DWORD *func, void **out_ps)
{
    PFN_Dev_CreateShader orig = (PFN_Dev_CreateShader)g_orig_CreatePS;
    HRESULT hr = orig ? orig(self, func, out_ps) : E_FAIL;
    DWORD ver = func ? func[0] : 0u;
    if (FAILED(hr)) {
        if (InterlockedIncrement(&g_cnt_CreatePS_fail) <= Y2K_DEV_SHADER_FAIL_CAP) {
            unsigned dwords = y2kbox_shader_dwords(func);
            DWORD tok1 = (func && dwords > 1u) ? func[1] : 0u;
            DWORD tok2 = (func && dwords > 2u) ? func[2] : 0u;
            char buf[224];
            snprintf(buf, sizeof(buf),
                     "Dev::CreatePixelShader FAIL(ver=0x%08lX dw=%u t1=0x%08lX t2=0x%08lX) -> 0x%08lX",
                     (unsigned long)ver, dwords, (unsigned long)tok1,
                     (unsigned long)tok2, (unsigned long)(DWORD)hr);
            y2kbox_d3d9_trace_write(buf);
        }
    } else if (y2kbox_record_seen_version(g_seen_ps_ver, ver)) {
        unsigned dwords = y2kbox_shader_dwords(func);
        char buf[160];
        snprintf(buf, sizeof(buf),
                 "Dev::CreatePixelShader OK first(ver=0x%08lX dw=%u)",
                 (unsigned long)ver, dwords);
        y2kbox_d3d9_trace_write(buf);
    }
    return hr;
}

void y2kbox_d3d9_trace_attach_device(void *d3d9_dev)
{
    if (!d3d9_dev || !y2kbox_d3d9_trace_enabled()) {
        return;
    }
    y2kbox_patch_vtable_slot(d3d9_dev, 16, (void *)hook_Dev_Reset, &g_orig_Reset);
    y2kbox_patch_vtable_slot(d3d9_dev, 23, (void *)hook_Dev_CreateTex, &g_orig_CreateTex);
    y2kbox_patch_vtable_slot(d3d9_dev, 24, (void *)hook_Dev_CreateVolTex, &g_orig_CreateVolTex);
    y2kbox_patch_vtable_slot(d3d9_dev, 25, (void *)hook_Dev_CreateCubeTex, &g_orig_CreateCubeTex);
    y2kbox_patch_vtable_slot(d3d9_dev, 26, (void *)hook_Dev_CreateVB, &g_orig_CreateVB);
    y2kbox_patch_vtable_slot(d3d9_dev, 27, (void *)hook_Dev_CreateIB, &g_orig_CreateIB);
    y2kbox_patch_vtable_slot(d3d9_dev, 28, (void *)hook_Dev_CreateRT, &g_orig_CreateRT);
    y2kbox_patch_vtable_slot(d3d9_dev, 29, (void *)hook_Dev_CreateDS, &g_orig_CreateDS);
    y2kbox_patch_vtable_slot(d3d9_dev, 30, (void *)hook_Dev_UpdateSurf, &g_orig_UpdateSurf);
    y2kbox_patch_vtable_slot(d3d9_dev, 31, (void *)hook_Dev_UpdateTex, &g_orig_UpdateTex);
    y2kbox_patch_vtable_slot(d3d9_dev, 32, (void *)hook_Dev_GetRTData, &g_orig_GetRTData);
    y2kbox_patch_vtable_slot(d3d9_dev, 34, (void *)hook_Dev_StretchRect, &g_orig_StretchRect);
    y2kbox_patch_vtable_slot(d3d9_dev, 36, (void *)hook_Dev_CreateOffscreen, &g_orig_CreateOffscreen);
    y2kbox_patch_vtable_slot(d3d9_dev, 37, (void *)hook_Dev_SetRT, &g_orig_SetRT);
    y2kbox_patch_vtable_slot(d3d9_dev, 39, (void *)hook_Dev_SetDS, &g_orig_SetDS);
    y2kbox_patch_vtable_slot(d3d9_dev, 51, (void *)hook_Dev_SetLight, &g_orig_SetLight);
    y2kbox_patch_vtable_slot(d3d9_dev, 77, (void *)hook_Dev_SetSWVP, &g_orig_SetSWVP);
    y2kbox_patch_vtable_slot(d3d9_dev, 81, (void *)hook_Dev_DrawPrim, &g_orig_DrawPrim);
    y2kbox_patch_vtable_slot(d3d9_dev, 82, (void *)hook_Dev_DrawIdxPrim, &g_orig_DrawIdxPrim);
    y2kbox_patch_vtable_slot(d3d9_dev, 86, (void *)hook_Dev_CreateVDecl, &g_orig_CreateVDecl);
    y2kbox_patch_vtable_slot(d3d9_dev, 91, (void *)hook_Dev_CreateVS, &g_orig_CreateVS);
    y2kbox_patch_vtable_slot(d3d9_dev, 106, (void *)hook_Dev_CreatePS, &g_orig_CreatePS);
}
