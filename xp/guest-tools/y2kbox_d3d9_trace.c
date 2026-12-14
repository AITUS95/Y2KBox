/*
 * Opt-in Direct3D 9 initialization call tracer for y2kbox_gpu.dll.
 *
 * Activates only when C:\y2kbox_d3d9_trace.txt already exists on disk.
 * Records IDirect3D9 capability/format checks and CreateDevice parameters +
 * HRESULTs so stubborn game startup failures can be diagnosed precisely.
 */

#include "y2kbox_d3d9_trace.h"
#include "y2kbox_d3d9_dev_trace.h"
#include <stdio.h>

#define Y2KBOX_TRACE_PATH "C:\\y2kbox_d3d9_trace.txt"

typedef HRESULT (WINAPI *PFN_D3D9_CheckDevType)(
    void *, UINT, UINT, UINT, UINT, BOOL);
typedef HRESULT (WINAPI *PFN_D3D9_CheckDevFmt)(
    void *, UINT, UINT, UINT, DWORD, UINT, UINT);
typedef HRESULT (WINAPI *PFN_D3D9_CheckDevMS)(
    void *, UINT, UINT, UINT, BOOL, UINT, DWORD *);
typedef HRESULT (WINAPI *PFN_D3D9_CheckDepth)(
    void *, UINT, UINT, UINT, UINT, UINT);
typedef HRESULT (WINAPI *PFN_D3D9_GetCaps)(
    void *, UINT, UINT, void *);
typedef HRESULT (WINAPI *PFN_D3D9_CreateDev)(
    void *, UINT, UINT, HWND, DWORD, Y2K_D3DPRESENT_PARAMETERS *, void **);

static volatile LONG g_trace_state = 0; /* 0 = unchecked, 1 = off, 2 = on */
static void *g_orig_CheckDevType = NULL;
static void *g_orig_CheckDevFmt = NULL;
static void *g_orig_CheckDevMS = NULL;
static void *g_orig_CheckDepth = NULL;
static void *g_orig_GetCaps = NULL;
static void *g_orig_CreateDev = NULL;

int y2kbox_d3d9_trace_enabled(void)
{
    LONG st = InterlockedCompareExchange(&g_trace_state, 0, 0);
    if (st == 0) {
        DWORD attrs = GetFileAttributesA(Y2KBOX_TRACE_PATH);
        st = (attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY)) ? 2 : 1;
        InterlockedExchange(&g_trace_state, st);
    }
    return st == 2;
}

void y2kbox_d3d9_trace_write(const char *msg)
{
    char full[640];
    char exe[MAX_PATH];
    const char *base;
    HANDLE h;
    int n;
    DWORD written = 0;

    if (!msg || !y2kbox_d3d9_trace_enabled()) {
        return;
    }

    if (GetModuleFileNameA(NULL, exe, sizeof(exe)) == 0) {
        y2kbox_copy_str(exe, sizeof(exe), "?");
    }
    exe[sizeof(exe) - 1] = '\0';
    base = strrchr(exe, '\\');
    base = base ? (base + 1) : exe;

    n = snprintf(full, sizeof(full), "[pid=%lu %s] %s\r\n",
                 (unsigned long)GetCurrentProcessId(), base, msg);
    if (n <= 0) {
        return;
    }
    if ((size_t)n >= sizeof(full)) {
        n = (int)(sizeof(full) - 1);
    }

    h = CreateFileA(Y2KBOX_TRACE_PATH, FILE_APPEND_DATA,
                    FILE_SHARE_READ | FILE_SHARE_WRITE,
                    NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) {
        WriteFile(h, full, (DWORD)n, &written, NULL);
        CloseHandle(h);
    }
}

static HRESULT WINAPI hook_CheckDevType(
    void *self, UINT adapter, UINT dev_type, UINT disp_fmt, UINT bb_fmt, BOOL windowed)
{
    PFN_D3D9_CheckDevType orig = (PFN_D3D9_CheckDevType)g_orig_CheckDevType;
    HRESULT hr = orig ? orig(self, adapter, dev_type, disp_fmt, bb_fmt, windowed) : E_FAIL;
    char buf[256];
    snprintf(buf, sizeof(buf),
             "CheckDeviceType(ad=%u type=%u disp=%u bb=%u win=%d) -> 0x%08lX",
             adapter, dev_type, disp_fmt, bb_fmt, (int)windowed, (unsigned long)hr);
    y2kbox_d3d9_trace_write(buf);
    return hr;
}

static HRESULT WINAPI hook_CheckDevFmt(
    void *self, UINT adapter, UINT dev_type, UINT adapter_fmt,
    DWORD usage, UINT rtype, UINT check_fmt)
{
    PFN_D3D9_CheckDevFmt orig = (PFN_D3D9_CheckDevFmt)g_orig_CheckDevFmt;
    HRESULT hr = orig ? orig(self, adapter, dev_type, adapter_fmt, usage, rtype, check_fmt) : E_FAIL;
    if (FAILED(hr)) {
        char buf[256];
        snprintf(buf, sizeof(buf),
                 "CheckDeviceFormat FAIL(ad=%u type=%u afmt=%u usage=0x%lX rtype=%u fmt=%u) -> 0x%08lX",
                 adapter, dev_type, adapter_fmt, (unsigned long)usage, rtype, check_fmt,
                 (unsigned long)hr);
        y2kbox_d3d9_trace_write(buf);
    }
    return hr;
}

static HRESULT WINAPI hook_CheckDevMS(
    void *self, UINT adapter, UINT dev_type, UINT surf_fmt,
    BOOL windowed, UINT ms_type, DWORD *quality)
{
    PFN_D3D9_CheckDevMS orig = (PFN_D3D9_CheckDevMS)g_orig_CheckDevMS;
    HRESULT hr = orig ? orig(self, adapter, dev_type, surf_fmt, windowed, ms_type, quality) : E_FAIL;
    char buf[256];
    snprintf(buf, sizeof(buf),
             "CheckDeviceMultiSampleType(ad=%u type=%u fmt=%u win=%d ms=%u) -> 0x%08lX (q=%lu)",
             adapter, dev_type, surf_fmt, (int)windowed, ms_type,
             (unsigned long)hr, quality ? (unsigned long)*quality : 0ul);
    y2kbox_d3d9_trace_write(buf);
    return hr;
}

static HRESULT WINAPI hook_CheckDepth(
    void *self, UINT adapter, UINT dev_type, UINT adapter_fmt, UINT rt_fmt, UINT ds_fmt)
{
    PFN_D3D9_CheckDepth orig = (PFN_D3D9_CheckDepth)g_orig_CheckDepth;
    HRESULT hr = orig ? orig(self, adapter, dev_type, adapter_fmt, rt_fmt, ds_fmt) : E_FAIL;
    char buf[256];
    snprintf(buf, sizeof(buf),
             "CheckDepthStencilMatch(ad=%u type=%u afmt=%u rt=%u ds=%u) -> 0x%08lX",
             adapter, dev_type, adapter_fmt, rt_fmt, ds_fmt, (unsigned long)hr);
    y2kbox_d3d9_trace_write(buf);
    return hr;
}

static HRESULT WINAPI hook_GetCaps(void *self, UINT adapter, UINT dev_type, void *caps)
{
    PFN_D3D9_GetCaps orig = (PFN_D3D9_GetCaps)g_orig_GetCaps;
    HRESULT hr = orig ? orig(self, adapter, dev_type, caps) : E_FAIL;
    char buf[448];
    if (SUCCEEDED(hr) && caps) {
        const DWORD *dw = (const DWORD *)caps;
        snprintf(buf, sizeof(buf),
                 "GetDeviceCaps(ad=%u type=%u) -> OK DevCaps=0x%08lX Misc=0x%08lX Rast=0x%08lX "
                 "Tex=0x%08lX TexOp=0x%08lX MaxTex=%lux%lu Streams=%lu Stride=%lu",
                 (unsigned)adapter, (unsigned)dev_type,
                 (unsigned long)dw[7], (unsigned long)dw[8], (unsigned long)dw[9],
                 (unsigned long)dw[15], (unsigned long)dw[36],
                 (unsigned long)dw[22], (unsigned long)dw[23],
                 (unsigned long)dw[47], (unsigned long)dw[48]);
        y2kbox_d3d9_trace_write(buf);
        snprintf(buf, sizeof(buf),
                 "GetDeviceCaps2(ad=%u type=%u) VS=0x%08lX MaxVSC=%lu PS=0x%08lX "
                 "Decl=0x%lX MRT=%lu SRFilt=0x%lX VS20=(0x%lX,%ld,%ld,%ld) "
                 "PS20=(0x%lX,%ld,%ld,%ld,%ld) MaxInst=(%lu,%lu) Slots30=(%lu,%lu)",
                 (unsigned)adapter, (unsigned)dev_type,
                 (unsigned long)dw[49], (unsigned long)dw[50], (unsigned long)dw[51],
                 (unsigned long)dw[59], (unsigned long)dw[60], (unsigned long)dw[61],
                 (unsigned long)dw[62], (long)(INT)dw[63], (long)(INT)dw[64], (long)(INT)dw[65],
                 (unsigned long)dw[66], (long)(INT)dw[67], (long)(INT)dw[68],
                 (long)(INT)dw[69], (long)(INT)dw[70],
                 (unsigned long)dw[72], (unsigned long)dw[73],
                 (unsigned long)dw[74], (unsigned long)dw[75]);
        y2kbox_d3d9_trace_write(buf);
    } else {
        snprintf(buf, sizeof(buf), "GetDeviceCaps(ad=%u type=%u) -> 0x%08lX",
                 (unsigned)adapter, (unsigned)dev_type, (unsigned long)hr);
        y2kbox_d3d9_trace_write(buf);
    }
    return hr;
}

static HRESULT WINAPI hook_CreateDev(
    void *self, UINT adapter, UINT dev_type, HWND focus_wnd, DWORD behavior,
    Y2K_D3DPRESENT_PARAMETERS *pp, void **out_dev)
{
    PFN_D3D9_CreateDev orig = (PFN_D3D9_CreateDev)g_orig_CreateDev;
    HRESULT hr = orig ? orig(self, adapter, dev_type, focus_wnd, behavior, pp, out_dev) : E_FAIL;
    char buf[384];
    if (pp) {
        snprintf(buf, sizeof(buf),
                 "CreateDevice(ad=%u type=%u beh=0x%lX %ux%u fmt=%u cnt=%u ms=%u/%lu "
                 "swap=%u win=%d ds=%d/%u flg=0x%lX hz=%u pi=0x%X) -> 0x%08lX",
                 (unsigned)adapter, (unsigned)dev_type, (unsigned long)behavior,
                 (unsigned)pp->BackBufferWidth, (unsigned)pp->BackBufferHeight,
                 (unsigned)pp->BackBufferFormat, (unsigned)pp->BackBufferCount,
                 (unsigned)pp->MultiSampleType, (unsigned long)pp->MultiSampleQuality,
                 (unsigned)pp->SwapEffect, (int)pp->Windowed,
                 (int)pp->EnableAutoDepthStencil, (unsigned)pp->AutoDepthStencilFormat,
                 (unsigned long)pp->Flags, (unsigned)pp->FullScreen_RefreshRateInHz,
                 (unsigned)pp->PresentationInterval, (unsigned long)hr);
    } else {
        snprintf(buf, sizeof(buf),
                 "CreateDevice(ad=%u type=%u beh=0x%lX pp=NULL) -> 0x%08lX",
                 (unsigned)adapter, (unsigned)dev_type, (unsigned long)behavior,
                 (unsigned long)hr);
    }
    y2kbox_d3d9_trace_write(buf);
    if (SUCCEEDED(hr) && out_dev && *out_dev) {
        y2kbox_d3d9_trace_attach_device(*out_dev);
    }
    return hr;
}

void y2kbox_d3d9_trace_attach_d3d9(void *d3d9_obj)
{
    if (!d3d9_obj || !y2kbox_d3d9_trace_enabled()) {
        return;
    }
    y2kbox_patch_vtable_slot(d3d9_obj, 9, (void *)hook_CheckDevType, &g_orig_CheckDevType);
    y2kbox_patch_vtable_slot(d3d9_obj, 10, (void *)hook_CheckDevFmt, &g_orig_CheckDevFmt);
    y2kbox_patch_vtable_slot(d3d9_obj, 11, (void *)hook_CheckDevMS, &g_orig_CheckDevMS);
    y2kbox_patch_vtable_slot(d3d9_obj, 12, (void *)hook_CheckDepth, &g_orig_CheckDepth);
    y2kbox_patch_vtable_slot(d3d9_obj, 14, (void *)hook_GetCaps, &g_orig_GetCaps);
    y2kbox_patch_vtable_slot(d3d9_obj, 16, (void *)hook_CreateDev, &g_orig_CreateDev);
}
