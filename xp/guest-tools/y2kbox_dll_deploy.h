/*
 * Windows XP-safe DLL deployment helpers for Y2KBoxTools.exe.
 *
 * Copies files with FILE_ATTRIBUTE_NORMAL (never propagating CD-ROM
 * FILE_ATTRIBUTE_READONLY), supports instant live replacement of an in-use
 * DLL via rename-and-replace, and falls back to reboot-deferred replacement.
 */

#ifndef Y2KBOX_DLL_DEPLOY_H
#define Y2KBOX_DLL_DEPLOY_H

#include "y2kbox_gpu_common.h"

void y2kbox_clear_readonly_attr(const char *path);
int y2kbox_copy_file_normal(const char *src, const char *dst, DWORD *out_err);
int y2kbox_swap_in_use_dll(const char *src, const char *dst, DWORD *out_err);
int y2kbox_stage_dll_for_reboot(const char *src, const char *dst, DWORD *out_err);
int y2kbox_remove_dll(const char *dst);

#endif /* Y2KBOX_DLL_DEPLOY_H */
