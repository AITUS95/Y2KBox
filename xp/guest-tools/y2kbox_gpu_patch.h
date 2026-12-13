/*
 * Hotpatch hooking, COM vtable patching, caller-module filtering, and OS
 * process denylist helpers for y2kbox_gpu.dll.
 */

#ifndef Y2KBOX_GPU_PATCH_H
#define Y2KBOX_GPU_PATCH_H

#include "y2kbox_gpu_common.h"

int y2kbox_install_hotpatch(void *target, void *detour, void **out_trampoline);
void y2kbox_patch_vtable_slot(void *com_obj, size_t slot_index,
                              void *hook_fn, void **orig_slot_storage);
int y2kbox_caller_is_gfx_runtime(const void *ret_addr);
int y2kbox_should_skip_current_process(void);

#endif /* Y2KBOX_GPU_PATCH_H */
