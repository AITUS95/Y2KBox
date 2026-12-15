/*
 * Opt-in Direct3D 9 IDirect3DDevice9 failure & shader tracer for
 * y2kbox_gpu.dll.
 *
 * Completely dormant (zero vtable hooks, zero I/O) unless
 * C:\y2kbox_d3d9_trace.txt already exists inside Windows XP.
 */

#ifndef Y2KBOX_D3D9_DEV_TRACE_H
#define Y2KBOX_D3D9_DEV_TRACE_H

#include "y2kbox_gpu_patch.h"

void y2kbox_d3d9_trace_attach_device(void *d3d9_dev);
void y2kbox_d3d9_trace_log_validate(
    HRESULT orig_hr, HRESULT final_hr, const DWORD *num_passes);

#endif /* Y2KBOX_D3D9_DEV_TRACE_H */
