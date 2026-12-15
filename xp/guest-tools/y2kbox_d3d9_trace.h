/*
 * Opt-in Direct3D 9 initialization call tracer for y2kbox_gpu.dll.
 *
 * Completely dormant (zero vtable hooks, zero I/O) unless the user creates
 * C:\y2kbox_d3d9_trace.txt inside Windows XP to diagnose a game's D3D9
 * adapter enumeration or CreateDevice failure.
 */

#ifndef Y2KBOX_D3D9_TRACE_H
#define Y2KBOX_D3D9_TRACE_H

#include "y2kbox_gpu_patch.h"

int y2kbox_d3d9_trace_enabled(void);
void y2kbox_d3d9_trace_write(const char *msg);
void y2kbox_d3d9_trace_attach_d3d9(void *d3d9_obj);
void y2kbox_d3d9_trace_log_create_device(
    UINT adapter, UINT dev_type, DWORD behavior,
    const Y2K_D3DPRESENT_PARAMETERS *pp, HRESULT hr);

#endif /* Y2KBOX_D3D9_TRACE_H */
