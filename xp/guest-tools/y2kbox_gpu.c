/*
 * Y2KBox Windows XP GPU Compatibility Identity Shim (y2kbox_gpu.dll)
 *
 * Keeps PCI\VEN_15AD&DEV_0405 and VMware Tools 10.0.12 (vmx_svga.sys /
 * vmx_fb.dll) untouched while intercepting D3D9, D3D8, DirectDraw7, and
 * EnumDisplayDevices adapter-identification calls so Windows XP games with
 * strict video-card whitelists (The Sims 2, SimCity 4, Oblivion, etc.) enable
 * full hardware 3D acceleration automatically without per-game hacks.
 *
 * Deployed once system-wide via Windows XP AppInit_DLLs. Never modifies
 * Windows system DLLs (Windows File Protection safe) and unloads immediately
 * in core Windows system processes.
 */

#include "y2kbox_gpu_common.h"

/* --- Minimal D3D9 / D3D8 / DDraw7 ABI layouts (32-bit x86 Windows XP) --- */

#pragma pack(push, 4)
typedef struct {
    char Driver[512];
    char Description[512];
    char DeviceName[32];
    LARGE_INTEGER DriverVersion;
    DWORD VendorId;
    DWORD DeviceId;
    DWORD SubSysId;
    DWORD Revision;
    GUID DeviceIdentifier;
    DWORD WHQLLevel;
} Y2K_D3DADAPTER_IDENTIFIER9;

typedef struct {
    char Driver[512];
    char Description[512];
    LARGE_INTEGER DriverVersion;
    DWORD VendorId;
    DWORD DeviceId;
    DWORD SubSysId;
    DWORD Revision;
    GUID DeviceIdentifier;
    DWORD WHQLLevel;
} Y2K_D3DADAPTER_IDENTIFIER8;
#pragma pack(pop)

typedef Y2K_D3DADAPTER_IDENTIFIER8 Y2K_DDDEVICEIDENTIFIER2;

typedef char y2k_check_d3d9_size[(sizeof(Y2K_D3DADAPTER_IDENTIFIER9) == 1100) ? 1 : -1];
typedef char y2k_check_d3d8_size[(sizeof(Y2K_D3DADAPTER_IDENTIFIER8) == 1068) ? 1 : -1];

/* IID_IDirectDraw7 = {15e65ec0-3b9c-11d2-b92f-00609797ea5b} */
static const GUID Y2K_IID_IDirectDraw7 = {
    0x15E65EC0u, 0x3B9Cu, 0x11D2u,
    { 0xB9, 0x2F, 0x00, 0x60, 0x97, 0x97, 0xEA, 0x5B }
};

/* --- Active GPU profile cache (lazily queried over VMPort GuestRPC) --- */

static volatile LONG g_profile_state = 0; /* 0 = uninit, 1 = resolving, 2 = ready */
static Y2KBoxGpuProfileId g_active_profile = Y2KBOX_PROFILE_NATIVE;

static const Y2KBoxGpuProfile *get_active_profile(void)
{
    LONG state = InterlockedCompareExchange(&g_profile_state, 0, 0);
    if (state != 2) {
        if (InterlockedCompareExchange(&g_profile_state, 1, 0) == 0) {
            Y2KBoxGpuProfileId id = Y2KBOX_PROFILE_NATIVE;
            if (y2kbox_query_host_gpu_profile(&id)) {
                g_active_profile = id;
            } else {
                g_active_profile = Y2KBOX_PROFILE_NATIVE;
            }
            InterlockedExchange(&g_profile_state, 2);
        } else {
            while (InterlockedCompareExchange(&g_profile_state, 0, 0) != 2) {
                Sleep(0);
            }
        }
    }
    return y2kbox_profile_by_id(g_active_profile);
}

static void copy_str_safe(char *dst, size_t cap, const char *src)
{
    size_t len;
    if (!dst || cap == 0) {
        return;
    }
    if (!src) {
        dst[0] = '\0';
        return;
    }
    len = strlen(src);
    if (len >= cap) {
        len = cap - 1;
    }
    memcpy(dst, src, len);
    dst[len] = '\0';
}

static void copy_wstr_ascii_safe(WCHAR *dst, size_t cap, const char *src)
{
    size_t i;
    if (!dst || cap == 0) {
        return;
    }
    if (!src) {
        dst[0] = L'\0';
        return;
    }
    for (i = 0; i + 1 < cap && src[i] != '\0'; i++) {
        dst[i] = (WCHAR)(unsigned char)src[i];
    }
    dst[i] = L'\0';
}

static volatile LONG g_saw_vmware_adapter = 0;

static int is_vmware_adapter_fields(DWORD vendor_id, DWORD device_id,
                                    const char *driver, const char *desc)
{
    if (vendor_id == Y2KBOX_VMWARE_VENDOR_ID &&
        device_id == Y2KBOX_VMWARE_DEVICE_ID) {
        return 1;
    }
    if (driver && (y2kbox_stricmp_ascii(driver, "vmx_fb.dll") == 0 ||
                   y2kbox_contains_ci_ascii(driver, "vmx_") ||
                   y2kbox_contains_ci_ascii(driver, "vm3d"))) {
        return 1;
    }
    if (desc && y2kbox_contains_ci_ascii(desc, "VMware SVGA")) {
        return 1;
    }
    if (InterlockedCompareExchange(&g_saw_vmware_adapter, 0, 0) != 0) {
        return 1;
    }
    return 0;
}

/* --- Windows XP SP2/SP3 atomic hotpatch hooking --- */

static int install_hotpatch(void *target, void *detour, void **out_trampoline)
{
    unsigned char *p = (unsigned char *)target;
    DWORD old_prot = 0;
    int i;
    int32_t rel;

    if (!p || !detour || !out_trampoline) {
        return 0;
    }
    /* Already hotpatched? */
    if (p[0] == 0xEBu && p[1] == 0xF9u) {
        return 0;
    }
    /* Require standard XP SP2/SP3 hotpatch prologue: 5x (NOP/INT3) + mov edi, edi */
    if (p[0] != 0x8Bu || p[1] != 0xFFu) {
        return 0;
    }
    for (i = -5; i < 0; i++) {
        if (p[i] != 0x90u && p[i] != 0xCCu) {
            return 0;
        }
    }

    if (!VirtualProtect(p - 5, 7, PAGE_EXECUTE_READWRITE, &old_prot)) {
        return 0;
    }

    rel = (int32_t)((uintptr_t)detour - (uintptr_t)p);
    p[-5] = 0xE9u;
    memcpy(p - 4, &rel, sizeof(rel));
    *out_trampoline = (void *)(p + 2);

    /* Atomic 2-byte short jump back to p[-5] */
    *(volatile uint16_t *)p = 0xF9EBu;

    FlushInstructionCache(GetCurrentProcess(), p - 5, 7);
    VirtualProtect(p - 5, 7, old_prot, &old_prot);
    return 1;
}

static void patch_vtable_slot(void *com_obj, size_t slot_index,
                              void *hook_fn, void **orig_slot_storage)
{
    void **vtable;
    void *cur;
    DWORD old_prot = 0;

    if (!com_obj || !hook_fn || !orig_slot_storage) {
        return;
    }
    vtable = *(void ***)com_obj;
    if (!vtable) {
        return;
    }
    cur = vtable[slot_index];
    if (!cur || cur == hook_fn) {
        return;
    }

    void *saved = InterlockedCompareExchangePointer(orig_slot_storage, cur, NULL);
    if (saved != NULL && saved != cur) {
        /* Distinct COM implementation vtable; do not redirect to mismatched orig. */
        return;
    }

    if (VirtualProtect(&vtable[slot_index], sizeof(void *),
                       PAGE_EXECUTE_READWRITE, &old_prot)) {
        InterlockedExchangePointer(&vtable[slot_index], hook_fn);
        VirtualProtect(&vtable[slot_index], sizeof(void *), old_prot, &old_prot);
    }
}

/* --- Direct3D 9 hook --- */

typedef void *(WINAPI *PFN_Direct3DCreate9)(UINT);
typedef HRESULT (WINAPI *PFN_D3D9_GetAdapterIdentifier)(
    void *self, UINT adapter, DWORD flags, Y2K_D3DADAPTER_IDENTIFIER9 *ident);

static PFN_Direct3DCreate9 g_orig_Direct3DCreate9 = NULL;
static void *g_orig_D3D9_GetAdapterIdentifier = NULL;
static volatile LONG g_d3d9_hooked = 0;

static HRESULT WINAPI hook_D3D9_GetAdapterIdentifier(
    void *self, UINT adapter, DWORD flags, Y2K_D3DADAPTER_IDENTIFIER9 *ident)
{
    PFN_D3D9_GetAdapterIdentifier orig =
        (PFN_D3D9_GetAdapterIdentifier)g_orig_D3D9_GetAdapterIdentifier;
    HRESULT hr = orig ? orig(self, adapter, flags, ident) : E_FAIL;

    if (SUCCEEDED(hr) && ident) {
        const Y2KBoxGpuProfile *prof = get_active_profile();
        if (prof->id != Y2KBOX_PROFILE_NATIVE &&
            is_vmware_adapter_fields(ident->VendorId, ident->DeviceId,
                                     ident->Driver, ident->Description)) {
            copy_str_safe(ident->Driver, sizeof(ident->Driver), prof->driver);
            copy_str_safe(ident->Description, sizeof(ident->Description), prof->description);
            /* Preserve ident->DeviceName (e.g. \\.\DISPLAY1) verbatim! */
            ident->DriverVersion.HighPart = (LONG)prof->ver_high;
            ident->DriverVersion.LowPart = prof->ver_low;
            ident->VendorId = prof->vendor_id;
            ident->DeviceId = prof->device_id;
            ident->SubSysId = prof->subsys_id;
            ident->Revision = prof->revision;
            ident->DeviceIdentifier = prof->device_guid;
            ident->WHQLLevel = 1;
        }
    }
    return hr;
}

static void *WINAPI hook_Direct3DCreate9(UINT sdk_version)
{
    void *obj = g_orig_Direct3DCreate9 ? g_orig_Direct3DCreate9(sdk_version) : NULL;
    if (obj) {
        /* IDirect3D9::GetAdapterIdentifier is vtable slot 5 */
        patch_vtable_slot(obj, 5, (void *)hook_D3D9_GetAdapterIdentifier,
                          &g_orig_D3D9_GetAdapterIdentifier);
    }
    return obj;
}

static void try_hook_d3d9(HMODULE mod)
{
    void *fn;
    if (!mod || InterlockedCompareExchange(&g_d3d9_hooked, 1, 0) != 0) {
        return;
    }
    fn = (void *)GetProcAddress(mod, "Direct3DCreate9");
    if (!fn || !install_hotpatch(fn, (void *)hook_Direct3DCreate9,
                                 (void **)&g_orig_Direct3DCreate9)) {
        InterlockedExchange(&g_d3d9_hooked, 0);
    }
}

/* --- Direct3D 8 hook --- */

typedef void *(WINAPI *PFN_Direct3DCreate8)(UINT);
typedef HRESULT (WINAPI *PFN_D3D8_GetAdapterIdentifier)(
    void *self, UINT adapter, DWORD flags, Y2K_D3DADAPTER_IDENTIFIER8 *ident);

static PFN_Direct3DCreate8 g_orig_Direct3DCreate8 = NULL;
static void *g_orig_D3D8_GetAdapterIdentifier = NULL;
static volatile LONG g_d3d8_hooked = 0;

static HRESULT WINAPI hook_D3D8_GetAdapterIdentifier(
    void *self, UINT adapter, DWORD flags, Y2K_D3DADAPTER_IDENTIFIER8 *ident)
{
    PFN_D3D8_GetAdapterIdentifier orig =
        (PFN_D3D8_GetAdapterIdentifier)g_orig_D3D8_GetAdapterIdentifier;
    HRESULT hr = orig ? orig(self, adapter, flags, ident) : E_FAIL;

    if (SUCCEEDED(hr) && ident) {
        const Y2KBoxGpuProfile *prof = get_active_profile();
        if (prof->id != Y2KBOX_PROFILE_NATIVE &&
            is_vmware_adapter_fields(ident->VendorId, ident->DeviceId,
                                     ident->Driver, ident->Description)) {
            copy_str_safe(ident->Driver, sizeof(ident->Driver), prof->driver);
            copy_str_safe(ident->Description, sizeof(ident->Description), prof->description);
            ident->DriverVersion.HighPart = (LONG)prof->ver_high;
            ident->DriverVersion.LowPart = prof->ver_low;
            ident->VendorId = prof->vendor_id;
            ident->DeviceId = prof->device_id;
            ident->SubSysId = prof->subsys_id;
            ident->Revision = prof->revision;
            ident->DeviceIdentifier = prof->device_guid;
            ident->WHQLLevel = 1;
        }
    }
    return hr;
}

static void *WINAPI hook_Direct3DCreate8(UINT sdk_version)
{
    void *obj = g_orig_Direct3DCreate8 ? g_orig_Direct3DCreate8(sdk_version) : NULL;
    if (obj) {
        /* IDirect3D8::GetAdapterIdentifier is vtable slot 5 */
        patch_vtable_slot(obj, 5, (void *)hook_D3D8_GetAdapterIdentifier,
                          &g_orig_D3D8_GetAdapterIdentifier);
    }
    return obj;
}

static void try_hook_d3d8(HMODULE mod)
{
    void *fn;
    if (!mod || InterlockedCompareExchange(&g_d3d8_hooked, 1, 0) != 0) {
        return;
    }
    fn = (void *)GetProcAddress(mod, "Direct3DCreate8");
    if (!fn || !install_hotpatch(fn, (void *)hook_Direct3DCreate8,
                                 (void **)&g_orig_Direct3DCreate8)) {
        InterlockedExchange(&g_d3d8_hooked, 0);
    }
}

/* --- DirectDraw 7 hook --- */

typedef HRESULT (WINAPI *PFN_DirectDrawCreateEx)(
    GUID *lpGuid, void **lplpDD, const GUID *iid, void *pUnkOuter);
typedef HRESULT (WINAPI *PFN_DD7_GetDeviceIdentifier)(
    void *self, Y2K_DDDEVICEIDENTIFIER2 *dddi, DWORD flags);

static PFN_DirectDrawCreateEx g_orig_DirectDrawCreateEx = NULL;
static void *g_orig_DD7_GetDeviceIdentifier = NULL;
static volatile LONG g_ddraw_hooked = 0;

static HRESULT WINAPI hook_DD7_GetDeviceIdentifier(
    void *self, Y2K_DDDEVICEIDENTIFIER2 *dddi, DWORD flags)
{
    PFN_DD7_GetDeviceIdentifier orig =
        (PFN_DD7_GetDeviceIdentifier)g_orig_DD7_GetDeviceIdentifier;
    HRESULT hr = orig ? orig(self, dddi, flags) : E_FAIL;

    if (SUCCEEDED(hr) && dddi) {
        const Y2KBoxGpuProfile *prof = get_active_profile();
        if (prof->id != Y2KBOX_PROFILE_NATIVE &&
            is_vmware_adapter_fields(dddi->VendorId, dddi->DeviceId,
                                     dddi->Driver, dddi->Description)) {
            copy_str_safe(dddi->Driver, sizeof(dddi->Driver), prof->driver);
            copy_str_safe(dddi->Description, sizeof(dddi->Description), prof->description);
            dddi->DriverVersion.HighPart = (LONG)prof->ver_high;
            dddi->DriverVersion.LowPart = prof->ver_low;
            dddi->VendorId = prof->vendor_id;
            dddi->DeviceId = prof->device_id;
            dddi->SubSysId = prof->subsys_id;
            dddi->Revision = prof->revision;
            dddi->DeviceIdentifier = prof->device_guid;
            dddi->WHQLLevel = 1;
        }
    }
    return hr;
}

static HRESULT WINAPI hook_DirectDrawCreateEx(
    GUID *lpGuid, void **lplpDD, const GUID *iid, void *pUnkOuter)
{
    HRESULT hr = g_orig_DirectDrawCreateEx ?
        g_orig_DirectDrawCreateEx(lpGuid, lplpDD, iid, pUnkOuter) : E_FAIL;
    if (SUCCEEDED(hr) && lplpDD && *lplpDD && iid &&
        memcmp(iid, &Y2K_IID_IDirectDraw7, sizeof(GUID)) == 0) {
        /* IDirectDraw7::GetDeviceIdentifier is vtable slot 27 */
        patch_vtable_slot(*lplpDD, 27, (void *)hook_DD7_GetDeviceIdentifier,
                          &g_orig_DD7_GetDeviceIdentifier);
    }
    return hr;
}

static void try_hook_ddraw(HMODULE mod)
{
    void *fn;
    if (!mod || InterlockedCompareExchange(&g_ddraw_hooked, 1, 0) != 0) {
        return;
    }
    fn = (void *)GetProcAddress(mod, "DirectDrawCreateEx");
    if (!fn || !install_hotpatch(fn, (void *)hook_DirectDrawCreateEx,
                                 (void **)&g_orig_DirectDrawCreateEx)) {
        InterlockedExchange(&g_ddraw_hooked, 0);
    }
}

static void check_and_hook_loaded_gfx_dlls(void)
{
    HMODULE mod;
    if (InterlockedCompareExchange(&g_d3d9_hooked, 0, 0) == 0) {
        mod = GetModuleHandleA("d3d9.dll");
        if (mod) {
            try_hook_d3d9(mod);
        }
    }
    if (InterlockedCompareExchange(&g_d3d8_hooked, 0, 0) == 0) {
        mod = GetModuleHandleA("d3d8.dll");
        if (mod) {
            try_hook_d3d8(mod);
        }
    }
    if (InterlockedCompareExchange(&g_ddraw_hooked, 0, 0) == 0) {
        mod = GetModuleHandleA("ddraw.dll");
        if (mod) {
            try_hook_ddraw(mod);
        }
    }
}

/* --- EnumDisplayDevicesA/W hooks --- */

typedef BOOL (WINAPI *PFN_EnumDisplayDevicesA)(
    LPCSTR lpDevice, DWORD iDevNum, PDISPLAY_DEVICEA lpDisplayDevice, DWORD dwFlags);
typedef BOOL (WINAPI *PFN_EnumDisplayDevicesW)(
    LPCWSTR lpDevice, DWORD iDevNum, PDISPLAY_DEVICEW lpDisplayDevice, DWORD dwFlags);

static PFN_EnumDisplayDevicesA g_orig_EnumDisplayDevicesA = NULL;
static PFN_EnumDisplayDevicesW g_orig_EnumDisplayDevicesW = NULL;

static int is_vmware_pnp_id_a(const char *dev_id)
{
    return dev_id &&
           y2kbox_contains_ci_ascii(dev_id, "VEN_15AD") &&
           y2kbox_contains_ci_ascii(dev_id, "DEV_0405");
}

static int is_vmware_pnp_id_w(const WCHAR *dev_id)
{
    char ascii[128];
    size_t i;
    if (!dev_id) {
        return 0;
    }
    for (i = 0; i + 1 < sizeof(ascii) && dev_id[i] != L'\0'; i++) {
        ascii[i] = (dev_id[i] < 128) ? (char)dev_id[i] : '?';
    }
    ascii[i] = '\0';
    return is_vmware_pnp_id_a(ascii);
}

static BOOL WINAPI hook_EnumDisplayDevicesA(
    LPCSTR lpDevice, DWORD iDevNum, PDISPLAY_DEVICEA lpDisplayDevice, DWORD dwFlags)
{
    BOOL ok = g_orig_EnumDisplayDevicesA ?
        g_orig_EnumDisplayDevicesA(lpDevice, iDevNum, lpDisplayDevice, dwFlags) : FALSE;
    if (ok && lpDevice == NULL && lpDisplayDevice &&
        lpDisplayDevice->cb >= sizeof(DISPLAY_DEVICEA)) {
        const Y2KBoxGpuProfile *prof = get_active_profile();
        if (is_vmware_pnp_id_a(lpDisplayDevice->DeviceID)) {
            InterlockedExchange(&g_saw_vmware_adapter, 1);
            if (prof->id != Y2KBOX_PROFILE_NATIVE) {
                copy_str_safe(lpDisplayDevice->DeviceString,
                              sizeof(lpDisplayDevice->DeviceString),
                              prof->description);
                copy_str_safe(lpDisplayDevice->DeviceID,
                              sizeof(lpDisplayDevice->DeviceID),
                              prof->pnp_device_id);
            }
        }
    }
    return ok;
}

static BOOL WINAPI hook_EnumDisplayDevicesW(
    LPCWSTR lpDevice, DWORD iDevNum, PDISPLAY_DEVICEW lpDisplayDevice, DWORD dwFlags)
{
    BOOL ok = g_orig_EnumDisplayDevicesW ?
        g_orig_EnumDisplayDevicesW(lpDevice, iDevNum, lpDisplayDevice, dwFlags) : FALSE;
    if (ok && lpDevice == NULL && lpDisplayDevice &&
        lpDisplayDevice->cb >= sizeof(DISPLAY_DEVICEW)) {
        const Y2KBoxGpuProfile *prof = get_active_profile();
        if (is_vmware_pnp_id_w(lpDisplayDevice->DeviceID)) {
            InterlockedExchange(&g_saw_vmware_adapter, 1);
            if (prof->id != Y2KBOX_PROFILE_NATIVE) {
                copy_wstr_ascii_safe(lpDisplayDevice->DeviceString,
                                     sizeof(lpDisplayDevice->DeviceString) / sizeof(WCHAR),
                                     prof->description);
                copy_wstr_ascii_safe(lpDisplayDevice->DeviceID,
                                     sizeof(lpDisplayDevice->DeviceID) / sizeof(WCHAR),
                                     prof->pnp_device_id);
            }
        }
    }
    return ok;
}

/* --- LoadLibrary hooks (catch dynamically loaded d3d9/d3d8/ddraw) --- */

typedef HMODULE (WINAPI *PFN_LoadLibraryA)(LPCSTR);
typedef HMODULE (WINAPI *PFN_LoadLibraryW)(LPCWSTR);
typedef HMODULE (WINAPI *PFN_LoadLibraryExA)(LPCSTR, HANDLE, DWORD);
typedef HMODULE (WINAPI *PFN_LoadLibraryExW)(LPCWSTR, HANDLE, DWORD);

static PFN_LoadLibraryA g_orig_LoadLibraryA = NULL;
static PFN_LoadLibraryW g_orig_LoadLibraryW = NULL;
static PFN_LoadLibraryExA g_orig_LoadLibraryExA = NULL;
static PFN_LoadLibraryExW g_orig_LoadLibraryExW = NULL;

static void maybe_hook_loaded_name_a(LPCSTR name, HMODULE mod)
{
    if (!name || !mod) {
        return;
    }
    if (y2kbox_contains_ci_ascii(name, "d3d9")) {
        try_hook_d3d9(mod);
    } else if (y2kbox_contains_ci_ascii(name, "d3d8")) {
        try_hook_d3d8(mod);
    } else if (y2kbox_contains_ci_ascii(name, "ddraw")) {
        try_hook_ddraw(mod);
    }
}

static void maybe_hook_loaded_name_w(LPCWSTR name, HMODULE mod)
{
    char ascii[MAX_PATH];
    size_t i;
    if (!name || !mod) {
        return;
    }
    for (i = 0; i + 1 < sizeof(ascii) && name[i] != L'\0'; i++) {
        ascii[i] = (name[i] < 128) ? (char)name[i] : '?';
    }
    ascii[i] = '\0';
    maybe_hook_loaded_name_a(ascii, mod);
}

static HMODULE WINAPI hook_LoadLibraryA(LPCSTR lpLibFileName)
{
    HMODULE mod = g_orig_LoadLibraryA ? g_orig_LoadLibraryA(lpLibFileName) : NULL;
    maybe_hook_loaded_name_a(lpLibFileName, mod);
    return mod;
}

static HMODULE WINAPI hook_LoadLibraryW(LPCWSTR lpLibFileName)
{
    HMODULE mod = g_orig_LoadLibraryW ? g_orig_LoadLibraryW(lpLibFileName) : NULL;
    maybe_hook_loaded_name_w(lpLibFileName, mod);
    return mod;
}

static HMODULE WINAPI hook_LoadLibraryExA(LPCSTR lpLibFileName, HANDLE hFile, DWORD dwFlags)
{
    HMODULE mod = g_orig_LoadLibraryExA ?
        g_orig_LoadLibraryExA(lpLibFileName, hFile, dwFlags) : NULL;
    if (!(dwFlags & (LOAD_LIBRARY_AS_DATAFILE | DONT_RESOLVE_DLL_REFERENCES))) {
        maybe_hook_loaded_name_a(lpLibFileName, mod);
    }
    return mod;
}

static HMODULE WINAPI hook_LoadLibraryExW(LPCWSTR lpLibFileName, HANDLE hFile, DWORD dwFlags)
{
    HMODULE mod = g_orig_LoadLibraryExW ?
        g_orig_LoadLibraryExW(lpLibFileName, hFile, dwFlags) : NULL;
    if (!(dwFlags & (LOAD_LIBRARY_AS_DATAFILE | DONT_RESOLVE_DLL_REFERENCES))) {
        maybe_hook_loaded_name_w(lpLibFileName, mod);
    }
    return mod;
}

/* --- Process denylist (never stay resident in core Windows OS processes) --- */

static int should_skip_current_process(void)
{
    static const char *const denylist[] = {
        "smss.exe", "csrss.exe", "winlogon.exe", "services.exe",
        "lsass.exe", "svchost.exe", "spoolsv.exe", "explorer.exe",
        "alg.exe", "ctfmon.exe", "wuauclt.exe", "wscntfy.exe",
        "taskmgr.exe", "msiexec.exe", "regedit.exe", "cmd.exe",
        "conime.exe", "dllhost.exe", "rundll32.exe", "mmc.exe"
    };
    char path[MAX_PATH];
    const char *base;
    size_t i;

    if (GetModuleFileNameA(NULL, path, sizeof(path)) == 0) {
        return 1;
    }
    path[sizeof(path) - 1] = '\0';

    base = strrchr(path, '\\');
    base = base ? (base + 1) : path;

    for (i = 0; i < sizeof(denylist) / sizeof(denylist[0]); i++) {
        if (y2kbox_stricmp_ascii(base, denylist[i]) == 0) {
            return 1;
        }
    }
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID reserved)
{
    (void)reserved;

    if (reason == DLL_PROCESS_ATTACH) {
        HMODULE hKernel32;
        HMODULE hUser32;

        DisableThreadLibraryCalls(hinst);
        if (should_skip_current_process()) {
            return FALSE;
        }

        hKernel32 = GetModuleHandleA("kernel32.dll");
        if (hKernel32) {
            install_hotpatch((void *)GetProcAddress(hKernel32, "LoadLibraryA"),
                             (void *)hook_LoadLibraryA,
                             (void **)&g_orig_LoadLibraryA);
            install_hotpatch((void *)GetProcAddress(hKernel32, "LoadLibraryW"),
                             (void *)hook_LoadLibraryW,
                             (void **)&g_orig_LoadLibraryW);
            install_hotpatch((void *)GetProcAddress(hKernel32, "LoadLibraryExA"),
                             (void *)hook_LoadLibraryExA,
                             (void **)&g_orig_LoadLibraryExA);
            install_hotpatch((void *)GetProcAddress(hKernel32, "LoadLibraryExW"),
                             (void *)hook_LoadLibraryExW,
                             (void **)&g_orig_LoadLibraryExW);
        }

        hUser32 = GetModuleHandleA("user32.dll");
        if (hUser32) {
            install_hotpatch((void *)GetProcAddress(hUser32, "EnumDisplayDevicesA"),
                             (void *)hook_EnumDisplayDevicesA,
                             (void **)&g_orig_EnumDisplayDevicesA);
            install_hotpatch((void *)GetProcAddress(hUser32, "EnumDisplayDevicesW"),
                             (void *)hook_EnumDisplayDevicesW,
                             (void **)&g_orig_EnumDisplayDevicesW);
        }

        check_and_hook_loaded_gfx_dlls();
    }
    return TRUE;
}
