/*
 * Windows XP SP2/SP3 atomic hotpatching, COM vtable patching, graphics
 * runtime caller detection, and OS process denylist for y2kbox_gpu.dll.
 */

#include "y2kbox_gpu_patch.h"

static const char *y2kbox_path_basename(const char *path)
{
    const char *base = strrchr(path, '\\');
    return base ? (base + 1) : path;
}

int y2kbox_install_hotpatch(void *target, void *detour, void **out_trampoline)
{
    unsigned char *p = (unsigned char *)target;
    DWORD old_prot = 0;
    int i;
    uint32_t rel_u;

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

    rel_u = (uint32_t)((uintptr_t)detour - (uintptr_t)p);
    p[-5] = 0xE9u;
    p[-4] = (unsigned char)(rel_u & 0xFFu);
    p[-3] = (unsigned char)((rel_u >> 8) & 0xFFu);
    p[-2] = (unsigned char)((rel_u >> 16) & 0xFFu);
    p[-1] = (unsigned char)((rel_u >> 24) & 0xFFu);
    *out_trampoline = (void *)(p + 2);

    /* Atomic 2-byte short jump back to p[-5] */
    *(volatile uint16_t *)p = 0xF9EBu;

    FlushInstructionCache(GetCurrentProcess(), p - 5, 7);
    VirtualProtect(p - 5, 7, old_prot, &old_prot);
    return 1;
}

void y2kbox_patch_vtable_slot(void *com_obj, size_t slot_index,
                              void *hook_fn, void **orig_slot_storage)
{
    void **vtable;
    void *cur;
    void *saved;
    DWORD old_prot = 0;

    if (!com_obj || !hook_fn || !orig_slot_storage) {
        return;
    }
    vtable = *(void ***)com_obj;
    if (!vtable) {
        return;
    }
    cur = vtable[slot_index];
    /*
     * Objects of one class share a vtable, so the slot may already hold this
     * hook. Never record the hook as its own "original" (infinite recursion).
     */
    if (!cur || cur == hook_fn ||
        InterlockedCompareExchangePointer(orig_slot_storage, NULL, NULL) == hook_fn) {
        return;
    }

    saved = InterlockedCompareExchangePointer(orig_slot_storage, cur, NULL);
    if (saved != NULL && saved != cur) {
        return;
    }

    if (VirtualProtect(&vtable[slot_index], sizeof(void *),
                       PAGE_EXECUTE_READWRITE, &old_prot)) {
        InterlockedExchangePointer(&vtable[slot_index], hook_fn);
        VirtualProtect(&vtable[slot_index], sizeof(void *), old_prot, &old_prot);
    }
}

/*
 * Returns 1 when EnumDisplayDevices is called internally by Windows' own
 * Direct3D / DirectDraw / GDI / VMware display runtime DLLs so those modules
 * always see the authentic PCI\VEN_15AD&DEV_0405 adapter during device init.
 */
int y2kbox_caller_is_gfx_runtime(const void *ret_addr)
{
    static const char *const runtime_dlls[] = {
        "d3d9.dll", "d3d8.dll", "ddraw.dll",
        "gdi32.dll", "user32.dll", "opengl32.dll",
        "vmx_fb.dll", "vm3dum.dll"
    };
    HMODULE mod = NULL;
    char path[MAX_PATH];
    const char *base;
    size_t i;

    if (!ret_addr) {
        return 0;
    }
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCSTR)ret_addr, &mod) || !mod) {
        return 0;
    }
    if (GetModuleFileNameA(mod, path, sizeof(path)) == 0) {
        return 0;
    }
    path[sizeof(path) - 1] = '\0';
    base = y2kbox_path_basename(path);

    for (i = 0; i < sizeof(runtime_dlls) / sizeof(runtime_dlls[0]); i++) {
        if (y2kbox_stricmp_ascii(base, runtime_dlls[i]) == 0) {
            return 1;
        }
    }
    return 0;
}

int y2kbox_should_skip_current_process(void)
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
    base = y2kbox_path_basename(path);

    for (i = 0; i < sizeof(denylist) / sizeof(denylist[0]); i++) {
        if (y2kbox_stricmp_ascii(base, denylist[i]) == 0) {
            return 1;
        }
    }
    return 0;
}
