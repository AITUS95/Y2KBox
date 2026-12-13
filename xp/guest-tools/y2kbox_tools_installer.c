/*
 * Y2KBox Windows XP Guest Tools Installer (Y2KBoxTools.exe)
 *
 * One-click native Windows XP utility that installs or uninstalls
 * y2kbox_gpu.dll into %SystemRoot%\System32 and registers it cleanly in
 * HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Windows\AppInit_DLLs.
 *
 * Also includes a live D3D9 adapter probe (spawned in a fresh child process)
 * so users immediately verify the GPU identity reported to XP games.
 */

#include "y2kbox_gpu_common.h"
#include <stdio.h>

#define APPINIT_REG_KEY   "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Windows"
#define APPINIT_REG_VALUE "AppInit_DLLs"
#define SHIM_DLL_NAME     "y2kbox_gpu.dll"

#define IDC_STATUS_TEXT   101
#define IDC_BTN_INSTALL   102
#define IDC_BTN_UNINSTALL 103
#define IDC_BTN_TEST      104
#define IDC_BTN_CLOSE     105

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
} ProbeD3D9Ident;
#pragma pack(pop)

typedef void *(WINAPI *PFN_D3DCreate9)(UINT);
typedef ULONG (WINAPI *PFN_IUnknown_Release)(void *);
typedef HRESULT (WINAPI *PFN_D3D9_GetIdent)(void *, UINT, DWORD, ProbeD3D9Ident *);

static HWND g_status_edit = NULL;

static void get_system32_dll_path(char *out, size_t cap)
{
    UINT len = GetSystemDirectoryA(out, (UINT)cap);
    if (len == 0 || len + sizeof("\\" SHIM_DLL_NAME) >= cap) {
        out[0] = '\0';
        return;
    }
    if (out[len - 1] != '\\') {
        out[len++] = '\\';
        out[len] = '\0';
    }
    strncat(out, SHIM_DLL_NAME, cap - len - 1);
}

static void get_local_dll_path(char *out, size_t cap)
{
    char *slash;
    if (GetModuleFileNameA(NULL, out, (DWORD)cap) == 0) {
        out[0] = '\0';
        return;
    }
    out[cap - 1] = '\0';
    slash = strrchr(out, '\\');
    if (slash) {
        slash[1] = '\0';
    } else {
        out[0] = '\0';
    }
    strncat(out, SHIM_DLL_NAME, cap - strlen(out) - 1);
}

static int read_appinit_value(char *out, size_t cap)
{
    HKEY key = NULL;
    DWORD type = 0;
    DWORD size = (DWORD)cap;
    LONG rc;

    out[0] = '\0';
    rc = RegOpenKeyExA(HKEY_LOCAL_MACHINE, APPINIT_REG_KEY, 0, KEY_READ, &key);
    if (rc != ERROR_SUCCESS) {
        return 0;
    }
    rc = RegQueryValueExA(key, APPINIT_REG_VALUE, NULL, &type, (LPBYTE)out, &size);
    RegCloseKey(key);
    if (rc != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ)) {
        out[0] = '\0';
        return 0;
    }
    out[cap - 1] = '\0';
    return 1;
}

static int appinit_contains_token(const char *list, const char *token)
{
    const char *p = list;
    size_t tok_len = strlen(token);
    while (*p) {
        while (*p == ' ' || *p == ',' || *p == '\t') {
            p++;
        }
        if (!*p) {
            break;
        }
        {
            const char *start = p;
            size_t len;
            while (*p && *p != ' ' && *p != ',' && *p != '\t') {
                p++;
            }
            len = (size_t)(p - start);
            if (len == tok_len) {
                char buf[64];
                if (len < sizeof(buf)) {
                    memcpy(buf, start, len);
                    buf[len] = '\0';
                    if (y2kbox_stricmp_ascii(buf, token) == 0) {
                        return 1;
                    }
                }
            }
        }
    }
    return 0;
}

static int update_appinit_registration(int enable, char *err_buf, size_t err_cap)
{
    char current[2048];
    char updated[2048];
    const char *p;
    HKEY key = NULL;
    LONG rc;

    read_appinit_value(current, sizeof(current));
    updated[0] = '\0';

    /* Rebuild token list without SHIM_DLL_NAME */
    p = current;
    while (*p) {
        const char *start;
        size_t len;
        while (*p == ' ' || *p == ',' || *p == '\t') {
            p++;
        }
        if (!*p) {
            break;
        }
        start = p;
        while (*p && *p != ' ' && *p != ',' && *p != '\t') {
            p++;
        }
        len = (size_t)(p - start);
        if (len > 0 && len < 260) {
            char tok[260];
            memcpy(tok, start, len);
            tok[len] = '\0';
            if (y2kbox_stricmp_ascii(tok, SHIM_DLL_NAME) != 0) {
                if (updated[0] != '\0') {
                    strncat(updated, " ", sizeof(updated) - strlen(updated) - 1);
                }
                strncat(updated, tok, sizeof(updated) - strlen(updated) - 1);
            }
        }
    }

    if (enable) {
        if (updated[0] != '\0') {
            strncat(updated, " ", sizeof(updated) - strlen(updated) - 1);
        }
        strncat(updated, SHIM_DLL_NAME, sizeof(updated) - strlen(updated) - 1);
    }

    rc = RegOpenKeyExA(HKEY_LOCAL_MACHINE, APPINIT_REG_KEY, 0, KEY_SET_VALUE, &key);
    if (rc != ERROR_SUCCESS) {
        snprintf(err_buf, err_cap,
                 "Cannot open Windows registry key (error %lu). Run as Administrator.",
                 (unsigned long)rc);
        return 0;
    }

    rc = RegSetValueExA(key, APPINIT_REG_VALUE, 0, REG_SZ,
                        (const BYTE *)updated, (DWORD)(strlen(updated) + 1));
    RegCloseKey(key);
    if (rc != ERROR_SUCCESS) {
        snprintf(err_buf, err_cap,
                 "Failed to write AppInit_DLLs (error %lu).", (unsigned long)rc);
        return 0;
    }
    return 1;
}

static int do_install(char *msg, size_t msg_cap)
{
    char src[MAX_PATH];
    char dst[MAX_PATH];
    char reg_err[256];

    get_local_dll_path(src, sizeof(src));
    get_system32_dll_path(dst, sizeof(dst));

    if (!src[0] || GetFileAttributesA(src) == INVALID_FILE_ATTRIBUTES) {
        snprintf(msg, msg_cap, "Missing %s alongside Y2KBoxTools.exe.", SHIM_DLL_NAME);
        return 0;
    }
    if (!dst[0]) {
        snprintf(msg, msg_cap, "Unable to locate Windows System32 directory.");
        return 0;
    }

    if (!CopyFileA(src, dst, FALSE)) {
        DWORD err = GetLastError();
        if (err == ERROR_SHARING_VIOLATION || err == ERROR_ACCESS_DENIED) {
            char tmp[MAX_PATH];
            snprintf(tmp, sizeof(tmp), "%s.new", dst);
            if (CopyFileA(src, tmp, FALSE) &&
                MoveFileExA(tmp, dst, MOVEFILE_REPLACE_EXISTING | MOVEFILE_DELAY_UNTIL_REBOOT)) {
                if (!update_appinit_registration(1, reg_err, sizeof(reg_err))) {
                    snprintf(msg, msg_cap, "%s", reg_err);
                    return 0;
                }
                snprintf(msg, msg_cap,
                         "Updated %s (replacement scheduled on next reboot because a running app is using the old copy).",
                         SHIM_DLL_NAME);
                return 1;
            }
        }
        snprintf(msg, msg_cap,
                 "Failed to copy %s to System32 (error %lu). Run as Administrator.",
                 SHIM_DLL_NAME, (unsigned long)err);
        return 0;
    }

    if (!update_appinit_registration(1, reg_err, sizeof(reg_err))) {
        snprintf(msg, msg_cap, "%s", reg_err);
        return 0;
    }

    snprintf(msg, msg_cap,
             "Y2KBox GPU Compatibility Helper installed!\r\n\r\n"
             "Every newly launched Direct3D 8/9/DirectDraw game will now "
             "automatically use the GPU identity selected in Y2KBox "
             "(Settings > Display) without per-game file edits.");
    return 1;
}

static int do_uninstall(char *msg, size_t msg_cap)
{
    char dst[MAX_PATH];
    char reg_err[256];

    if (!update_appinit_registration(0, reg_err, sizeof(reg_err))) {
        snprintf(msg, msg_cap, "%s", reg_err);
        return 0;
    }

    get_system32_dll_path(dst, sizeof(dst));
    if (dst[0] && GetFileAttributesA(dst) != INVALID_FILE_ATTRIBUTES) {
        if (!DeleteFileA(dst)) {
            MoveFileExA(dst, NULL, MOVEFILE_DELAY_UNTIL_REBOOT);
            snprintf(msg, msg_cap,
                     "Unregistered from AppInit_DLLs. %s will be removed on next reboot.",
                     SHIM_DLL_NAME);
            return 1;
        }
    }

    snprintf(msg, msg_cap,
             "Y2KBox GPU Compatibility Helper uninstalled cleanly.\r\n"
             "Games will now see the native VMware SVGA II adapter identity.");
    return 1;
}

static void probe_d3d9_identity(char *out, size_t cap)
{
    HMODULE hD3D9 = LoadLibraryA("d3d9.dll");
    PFN_D3DCreate9 pCreate;
    void *d3d9;
    void **vtable;
    PFN_D3D9_GetIdent pGetIdent;
    PFN_IUnknown_Release pRelease;
    ProbeD3D9Ident id;
    HRESULT hr;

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
    memset(&id, 0, sizeof(id));
    hr = pGetIdent(d3d9, 0, 0, &id);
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
             "  Vendor:Dev  : %04lX:%04lX (SubSys %08lX, Rev %02lX)\r\n"
             "  Driver      : %s\r\n"
             "  Version     : %u.%u.%u.%u",
             id.Description,
             (unsigned long)id.VendorId,
             (unsigned long)id.DeviceId,
             (unsigned long)id.SubSysId,
             (unsigned long)id.Revision,
             id.Driver,
             (unsigned)((id.DriverVersion.HighPart >> 16) & 0xFFFF),
             (unsigned)(id.DriverVersion.HighPart & 0xFFFF),
             (unsigned)((id.DriverVersion.LowPart >> 16) & 0xFFFF),
             (unsigned)(id.DriverVersion.LowPart & 0xFFFF));
}

static void run_child_probe_dialog(HWND owner)
{
    char exe[MAX_PATH];
    char cmd[MAX_PATH + 32];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;

    if (GetModuleFileNameA(NULL, exe, sizeof(exe)) == 0) {
        return;
    }
    exe[sizeof(exe) - 1] = '\0';
    snprintf(cmd, sizeof(cmd), "\"%s\" /probe-gui", exe);

    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    memset(&pi, 0, sizeof(pi));
    if (CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    } else {
        char buf[512];
        probe_d3d9_identity(buf, sizeof(buf));
        MessageBoxA(owner, buf, "Y2KBox D3D9 Identity Probe", MB_OK | MB_ICONINFORMATION);
    }
}

static void refresh_status_text(void)
{
    char dst[MAX_PATH];
    char appinit[2048];
    char status[1024];
    int dll_present;
    int reg_present;
    Y2KBoxGpuProfileId host_id = Y2KBOX_PROFILE_NATIVE;
    int host_connected;
    const Y2KBoxGpuProfile *prof;

    get_system32_dll_path(dst, sizeof(dst));
    dll_present = (dst[0] && GetFileAttributesA(dst) != INVALID_FILE_ATTRIBUTES);
    read_appinit_value(appinit, sizeof(appinit));
    reg_present = appinit_contains_token(appinit, SHIM_DLL_NAME);
    host_connected = y2kbox_query_host_gpu_profile(&host_id);
    prof = y2kbox_profile_by_id(host_id);

    snprintf(status, sizeof(status),
             "Y2KBox Windows XP GPU Compatibility Helper\r\n"
             "------------------------------------------------------------\r\n"
             "Helper Status : %s\r\n"
             "System32 DLL  : %s\r\n"
             "AppInit_DLLs  : %s\r\n"
             "Y2KBox Host   : %s\r\n"
             "Active Profile: %s (%04lX:%04lX)\r\n\r\n"
             "How it works:\r\n"
             "Keeps your VMware SVGA II driver (15AD:0405) intact while "
             "reporting a period-accurate GPU identity to Direct3D 8/9 and "
             "DirectDraw games that otherwise force software rendering.\r\n\r\n"
             "Change the GPU profile anytime in Y2KBox > Settings > Display.",
             (dll_present && reg_present) ? "INSTALLED" : "NOT INSTALLED",
             dll_present ? dst : "Not copied",
             reg_present ? "Registered" : "Not registered",
             host_connected ? "Connected via VMPort" : "Not detected (host profile unavailable)",
             host_connected ? prof->description : "N/A",
             host_connected ? (unsigned long)prof->vendor_id : 0ul,
             host_connected ? (unsigned long)prof->device_id : 0ul);

    if (g_status_edit) {
        SetWindowTextA(g_status_edit, status);
    }
}

static LRESULT CALLBACK main_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE: {
        HFONT font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
        HWND ctrl;

        g_status_edit = CreateWindowExA(
            WS_EX_CLIENTEDGE, "EDIT", "",
            WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_READONLY | WS_VSCROLL,
            14, 14, 456, 200, hwnd, (HMENU)(uintptr_t)IDC_STATUS_TEXT, NULL, NULL);
        SendMessageA(g_status_edit, WM_SETFONT, (WPARAM)font, TRUE);

        ctrl = CreateWindowA("BUTTON", "Install / Update",
                             WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                             14, 226, 120, 28, hwnd, (HMENU)(uintptr_t)IDC_BTN_INSTALL, NULL, NULL);
        SendMessageA(ctrl, WM_SETFONT, (WPARAM)font, TRUE);

        ctrl = CreateWindowA("BUTTON", "Uninstall",
                             WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                             144, 226, 95, 28, hwnd, (HMENU)(uintptr_t)IDC_BTN_UNINSTALL, NULL, NULL);
        SendMessageA(ctrl, WM_SETFONT, (WPARAM)font, TRUE);

        ctrl = CreateWindowA("BUTTON", "Test D3D9 Identity",
                             WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                             249, 226, 130, 28, hwnd, (HMENU)(uintptr_t)IDC_BTN_TEST, NULL, NULL);
        SendMessageA(ctrl, WM_SETFONT, (WPARAM)font, TRUE);

        ctrl = CreateWindowA("BUTTON", "Close",
                             WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                             389, 226, 81, 28, hwnd, (HMENU)(uintptr_t)IDC_BTN_CLOSE, NULL, NULL);
        SendMessageA(ctrl, WM_SETFONT, (WPARAM)font, TRUE);

        refresh_status_text();
        return 0;
    }
    case WM_COMMAND: {
        char result[512];
        switch (LOWORD(wp)) {
        case IDC_BTN_INSTALL:
            if (do_install(result, sizeof(result))) {
                refresh_status_text();
                MessageBoxA(hwnd, result, "Y2KBox Guest Tools", MB_OK | MB_ICONINFORMATION);
            } else {
                MessageBoxA(hwnd, result, "Y2KBox Guest Tools", MB_OK | MB_ICONERROR);
            }
            return 0;
        case IDC_BTN_UNINSTALL:
            if (do_uninstall(result, sizeof(result))) {
                refresh_status_text();
                MessageBoxA(hwnd, result, "Y2KBox Guest Tools", MB_OK | MB_ICONINFORMATION);
            } else {
                MessageBoxA(hwnd, result, "Y2KBox Guest Tools", MB_OK | MB_ICONERROR);
            }
            return 0;
        case IDC_BTN_TEST:
            run_child_probe_dialog(hwnd);
            return 0;
        case IDC_BTN_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        default:
            break;
        }
        break;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hinst, HINSTANCE hprev, LPSTR cmdline, int show)
{
    WNDCLASSA wc;
    HWND hwnd;
    MSG msg;

    (void)hprev;

    if (cmdline && cmdline[0]) {
        char result[512];
        if (y2kbox_contains_ci_ascii(cmdline, "/probe-gui")) {
            probe_d3d9_identity(result, sizeof(result));
            MessageBoxA(NULL, result, "Y2KBox D3D9 Identity Probe",
                        MB_OK | MB_ICONINFORMATION);
            return 0;
        }
        if (y2kbox_contains_ci_ascii(cmdline, "/install")) {
            return do_install(result, sizeof(result)) ? 0 : 1;
        }
        if (y2kbox_contains_ci_ascii(cmdline, "/uninstall")) {
            return do_uninstall(result, sizeof(result)) ? 0 : 1;
        }
    }

    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = main_wnd_proc;
    wc.hInstance = hinst;
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.lpszClassName = "Y2KBoxGuestToolsWnd";
    RegisterClassA(&wc);

    hwnd = CreateWindowExA(
        0, wc.lpszClassName, "Y2KBox Guest Tools - GPU Compatibility Helper",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 494, 300,
        NULL, NULL, hinst, NULL);
    if (!hwnd) {
        return 1;
    }

    ShowWindow(hwnd, show);
    UpdateWindow(hwnd);

    while (GetMessageA(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return 0;
}
