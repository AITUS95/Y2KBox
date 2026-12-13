/*
 * Windows XP-safe DLL deployment helpers for Y2KBoxTools.exe.
 */

#include "y2kbox_dll_deploy.h"
#include <stdio.h>

void y2kbox_clear_readonly_attr(const char *path)
{
    DWORD attrs = GetFileAttributesA(path);
    if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_READONLY)) {
        SetFileAttributesA(path, attrs & ~FILE_ATTRIBUTE_READONLY);
    }
}

int y2kbox_copy_file_normal(const char *src, const char *dst, DWORD *out_err)
{
    HANDLE h_src;
    HANDLE h_dst;
    BYTE buf[8192];
    DWORD err = ERROR_SUCCESS;
    int ok = 1;

    y2kbox_clear_readonly_attr(dst);
    h_src = CreateFileA(src, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                        NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h_src == INVALID_HANDLE_VALUE) {
        if (out_err) {
            *out_err = GetLastError();
        }
        return 0;
    }

    h_dst = CreateFileA(dst, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                        FILE_ATTRIBUTE_NORMAL, NULL);
    if (h_dst == INVALID_HANDLE_VALUE) {
        err = GetLastError();
        CloseHandle(h_src);
        if (out_err) {
            *out_err = err;
        }
        return 0;
    }

    for (;;) {
        DWORD n_read = 0;
        DWORD n_written = 0;
        if (!ReadFile(h_src, buf, sizeof(buf), &n_read, NULL)) {
            err = GetLastError();
            ok = 0;
            break;
        }
        if (n_read == 0) {
            break;
        }
        if (!WriteFile(h_dst, buf, n_read, &n_written, NULL) || n_written != n_read) {
            err = GetLastError();
            ok = 0;
            break;
        }
    }

    CloseHandle(h_dst);
    CloseHandle(h_src);
    if (!ok) {
        DeleteFileA(dst);
        if (out_err) {
            *out_err = err;
        }
        return 0;
    }
    SetFileAttributesA(dst, FILE_ATTRIBUTE_NORMAL);
    return 1;
}

int y2kbox_swap_in_use_dll(const char *src, const char *dst, DWORD *out_err)
{
    DWORD tick = GetTickCount();
    unsigned i;
    DWORD last_err = ERROR_ACCESS_DENIED;

    y2kbox_clear_readonly_attr(dst);
    for (i = 0; i < 8; i++) {
        char backup[MAX_PATH];
        snprintf(backup, sizeof(backup), "%s.old.%lu.%u",
                 dst, (unsigned long)tick, i);
        y2kbox_clear_readonly_attr(backup);
        DeleteFileA(backup);
        if (MoveFileExA(dst, backup, MOVEFILE_REPLACE_EXISTING)) {
            if (y2kbox_copy_file_normal(src, dst, &last_err)) {
                MoveFileExA(backup, NULL, MOVEFILE_DELAY_UNTIL_REBOOT);
                return 1;
            }
            MoveFileExA(backup, dst, MOVEFILE_REPLACE_EXISTING);
            break;
        }
        last_err = GetLastError();
    }
    if (out_err) {
        *out_err = last_err;
    }
    return 0;
}

int y2kbox_stage_dll_for_reboot(const char *src, const char *dst, DWORD *out_err)
{
    char tmp[MAX_PATH];
    DWORD err = ERROR_SUCCESS;

    snprintf(tmp, sizeof(tmp), "%s.new", dst);
    y2kbox_clear_readonly_attr(tmp);
    DeleteFileA(tmp);
    if (!y2kbox_copy_file_normal(src, tmp, &err)) {
        if (out_err) {
            *out_err = err;
        }
        return 0;
    }
    y2kbox_clear_readonly_attr(dst);
    if (!MoveFileExA(tmp, dst, MOVEFILE_REPLACE_EXISTING | MOVEFILE_DELAY_UNTIL_REBOOT)) {
        err = GetLastError();
        DeleteFileA(tmp);
        if (out_err) {
            *out_err = err;
        }
        return 0;
    }
    return 1;
}

int y2kbox_remove_dll(const char *dst)
{
    DWORD tick = GetTickCount();
    char backup[MAX_PATH];

    y2kbox_clear_readonly_attr(dst);
    if (DeleteFileA(dst)) {
        return 1;
    }
    snprintf(backup, sizeof(backup), "%s.del.%lu", dst, (unsigned long)tick);
    y2kbox_clear_readonly_attr(backup);
    DeleteFileA(backup);
    if (MoveFileExA(dst, backup, MOVEFILE_REPLACE_EXISTING)) {
        MoveFileExA(backup, NULL, MOVEFILE_DELAY_UNTIL_REBOOT);
        return 1;
    }
    MoveFileExA(dst, NULL, MOVEFILE_DELAY_UNTIL_REBOOT);
    return 0;
}
