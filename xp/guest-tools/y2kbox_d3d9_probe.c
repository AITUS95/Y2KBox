/*
 * Live Direct3D 9 adapter identity and HAL CreateDevice probe for
 * Y2KBoxTools.exe.
 */

#include "y2kbox_d3d9_probe.h"
#include <stdio.h>

#define Y2K_D3DDEVTYPE_HAL                       1u
#define Y2K_D3DFMT_X8R8G8B8                      22u
#define Y2K_D3DFMT_D24S8                         75u
#define Y2K_D3DRTYPE_SURFACE                     1u
#define Y2K_D3DUSAGE_RT_POSTPIXEL_BLEND          0x00080001u
#define Y2K_D3DSWAPEFFECT_DISCARD                1u
#define Y2K_D3DCREATE_HARDWARE_VERTEXPROCESSING  0x00000040u

typedef void *(WINAPI *PFN_D3DCreate9)(UINT);
typedef ULONG (WINAPI *PFN_IUnknown_Release)(void *);
typedef HRESULT (WINAPI *PFN_D3D9_GetIdent)(
    void *, UINT, DWORD, Y2K_D3DADAPTER_IDENTIFIER9 *);
typedef UINT (WINAPI *PFN_D3D9_GetModeCount)(void *, UINT, UINT);
typedef HRESULT (WINAPI *PFN_D3D9_GetDisplayMode)(
    void *, UINT, Y2K_D3DDISPLAYMODE *);
typedef HRESULT (WINAPI *PFN_D3D9_CheckDevType)(
    void *, UINT, UINT, UINT, UINT, BOOL);
typedef HRESULT (WINAPI *PFN_D3D9_CheckDevFmt)(
    void *, UINT, UINT, UINT, DWORD, UINT, UINT);
typedef HRESULT (WINAPI *PFN_D3D9_CreateDevice)(
    void *, UINT, UINT, HWND, DWORD, Y2K_D3DPRESENT_PARAMETERS *, void **);
typedef HRESULT (WINAPI *PFN_D3D9_Dev_Validate)(void *, DWORD *);

static HRESULT test_d3d9_hal_create_device(
    void *d3d9, void **vtable, HRESULT *out_validate_hr, DWORD *out_validate_passes)
{
    PFN_D3D9_CreateDevice pCreateDev = (PFN_D3D9_CreateDevice)vtable[16];
    HWND probe_wnd = CreateWindowExA(0, "STATIC", "Y2KBoxD3D9Probe",
                                     WS_POPUP, 0, 0, 320, 240,
                                     NULL, NULL, GetModuleHandleA(NULL), NULL);
    Y2K_D3DPRESENT_PARAMETERS pp;
    void *dev = NULL;
    HRESULT hr;

    if (!probe_wnd) {
        return E_FAIL;
    }

    pp.BackBufferWidth = 320;
    pp.BackBufferHeight = 240;
    pp.BackBufferFormat = Y2K_D3DFMT_X8R8G8B8;
    pp.BackBufferCount = 1;
    pp.MultiSampleType = 0;
    pp.MultiSampleQuality = 0;
    pp.SwapEffect = Y2K_D3DSWAPEFFECT_DISCARD;
    pp.hDeviceWindow = probe_wnd;
    pp.Windowed = TRUE;
    pp.EnableAutoDepthStencil = TRUE;
    pp.AutoDepthStencilFormat = Y2K_D3DFMT_D24S8;
    pp.Flags = 0;
    pp.FullScreen_RefreshRateInHz = 0;
    pp.PresentationInterval = 0;

    hr = pCreateDev(d3d9, 0, Y2K_D3DDEVTYPE_HAL, probe_wnd,
                    Y2K_D3DCREATE_HARDWARE_VERTEXPROCESSING, &pp, &dev);
    if (out_validate_hr) {
        *out_validate_hr = E_FAIL;
    }
    if (out_validate_passes) {
        *out_validate_passes = 0u;
    }
    if (SUCCEEDED(hr) && dev) {
        void **dev_vt = *(void ***)dev;
        PFN_D3D9_Dev_Validate pValidate = (PFN_D3D9_Dev_Validate)dev_vt[70];
        PFN_IUnknown_Release pDevRelease = (PFN_IUnknown_Release)dev_vt[2];
        DWORD passes = 0u;
        HRESULT vhr = pValidate ? pValidate(dev, &passes) : E_FAIL;
        if (out_validate_hr) {
            *out_validate_hr = vhr;
        }
        if (out_validate_passes) {
            *out_validate_passes = passes;
        }
        pDevRelease(dev);
    }
    DestroyWindow(probe_wnd);
    return hr;
}

void y2kbox_probe_d3d9_identity(char *out, size_t cap)
{
    HMODULE hD3D9 = LoadLibraryA("d3d9.dll");
    PFN_D3DCreate9 pCreate;
    void *d3d9;
    void **vtable;
    PFN_D3D9_GetIdent pGetIdent;
    PFN_D3D9_GetModeCount pGetModeCount;
    PFN_D3D9_GetDisplayMode pGetDisplayMode;
    PFN_D3D9_CheckDevType pCheckDevType;
    PFN_D3D9_CheckDevFmt pCheckDevFmt;
    PFN_IUnknown_Release pRelease;
    Y2K_D3DADAPTER_IDENTIFIER9 id;
    Y2K_D3DDISPLAYMODE dm;
    UINT mode_count;
    HRESULT hr;
    HRESULT hr_dm;
    HRESULT hr_chk_win;
    HRESULT hr_chk_fs;
    HRESULT hr_rt_blend;
    HRESULT hr_dev;
    HRESULT hr_val = E_FAIL;
    DWORD val_passes = 0u;

    if (!hD3D9) {
        snprintf(out, cap, "Direct3D 9 (d3d9.dll) is not installed on this system.");
        return;
    }
    pCreate = (PFN_D3DCreate9)(void *)GetProcAddress(hD3D9, "Direct3DCreate9");
    if (!pCreate) {
        FreeLibrary(hD3D9);
        snprintf(out, cap, "Direct3DCreate9 export not found in d3d9.dll.");
        return;
    }

    d3d9 = pCreate(32 /* D3D_SDK_VERSION */);
    if (!d3d9) {
        FreeLibrary(hD3D9);
        snprintf(out, cap, "Direct3DCreate9 returned NULL.");
        return;
    }

    vtable = *(void ***)d3d9;
    pRelease = (PFN_IUnknown_Release)vtable[2];
    pGetIdent = (PFN_D3D9_GetIdent)vtable[5];
    pGetModeCount = (PFN_D3D9_GetModeCount)vtable[6];
    pGetDisplayMode = (PFN_D3D9_GetDisplayMode)vtable[8];
    pCheckDevType = (PFN_D3D9_CheckDevType)vtable[9];
    pCheckDevFmt = (PFN_D3D9_CheckDevFmt)vtable[10];

    memset(&id, 0, sizeof(id));
    memset(&dm, 0, sizeof(dm));
    hr = pGetIdent(d3d9, 0, 0, &id);
    mode_count = pGetModeCount(d3d9, 0, Y2K_D3DFMT_X8R8G8B8);
    hr_dm = pGetDisplayMode(d3d9, 0, &dm);
    hr_chk_win = pCheckDevType(d3d9, 0, Y2K_D3DDEVTYPE_HAL,
                               Y2K_D3DFMT_X8R8G8B8, Y2K_D3DFMT_X8R8G8B8, TRUE);
    hr_chk_fs = pCheckDevType(d3d9, 0, Y2K_D3DDEVTYPE_HAL,
                              Y2K_D3DFMT_X8R8G8B8, Y2K_D3DFMT_X8R8G8B8, FALSE);
    hr_rt_blend = pCheckDevFmt(d3d9, 0, Y2K_D3DDEVTYPE_HAL,
                               Y2K_D3DFMT_X8R8G8B8,
                               Y2K_D3DUSAGE_RT_POSTPIXEL_BLEND,
                               Y2K_D3DRTYPE_SURFACE, Y2K_D3DFMT_X8R8G8B8);
    hr_dev = test_d3d9_hal_create_device(d3d9, vtable, &hr_val, &val_passes);

    pRelease(d3d9);
    FreeLibrary(hD3D9);

    if (FAILED(hr)) {
        snprintf(out, cap, "IDirect3D9::GetAdapterIdentifier failed (0x%08lX).",
                 (unsigned long)hr);
        return;
    }

    snprintf(out, cap,
             "D3D9 Adapter 0 Identity (as seen by games):\r\n"
             "  Description : %s\r\n"
             "  Device      : %s\r\n"
             "  Vendor:Dev  : %04lX:%04lX (SubSys %08lX, Rev %02lX)\r\n"
             "  Driver      : %s\r\n"
             "  Version     : %u.%u.%u.%u\r\n"
             "  DesktopMode : %ux%u @ %uHz (fmt %u, hr 0x%08lX)\r\n"
             "  X8R8G8B8Cnt : %u modes\r\n"
             "  HAL Check   : Win=0x%08lX FS=0x%08lX RTBlend=0x%08lX\r\n"
             "  CreateDev   : %s (0x%08lX)\r\n"
             "  ValidateDev : %s (0x%08lX, passes=%lu)",
             id.Description,
             id.DeviceName,
             (unsigned long)id.VendorId,
             (unsigned long)id.DeviceId,
             (unsigned long)id.SubSysId,
             (unsigned long)id.Revision,
             id.Driver,
             (unsigned)((id.DriverVersion.HighPart >> 16) & 0xFFFF),
             (unsigned)(id.DriverVersion.HighPart & 0xFFFF),
             (unsigned)((id.DriverVersion.LowPart >> 16) & 0xFFFF),
             (unsigned)(id.DriverVersion.LowPart & 0xFFFF),
             dm.Width, dm.Height, dm.RefreshRate, dm.Format, (unsigned long)hr_dm,
             mode_count,
             (unsigned long)hr_chk_win, (unsigned long)hr_chk_fs,
             (unsigned long)hr_rt_blend,
             SUCCEEDED(hr_dev) ? "OK" : "FAILED", (unsigned long)hr_dev,
             SUCCEEDED(hr_val) ? "OK" : "FAILED", (unsigned long)hr_val,
             (unsigned long)val_passes);
}
