/*
 * Opt-in Direct3D 8/9 frame-time telemetry probe for y2kbox_gpu.dll.
 *
 * Completely dormant (zero vtable hooks, zero VMPort I/O) unless
 * guestinfo.y2kbox.telemetry_enabled is "1" on the host, or (when the host
 * value is unset) C:\y2kbox_d3d_telemetry.txt exists inside Windows XP.
 */

#ifndef Y2KBOX_D3D_PERF_H
#define Y2KBOX_D3D_PERF_H

#include "y2kbox_gpu_patch.h"

int y2kbox_d3d_perf_enabled(void);
void y2kbox_d3d_perf_attach_d3d9(void *d3d9_obj);
void y2kbox_d3d_perf_attach_d3d8(void *d3d8_obj);

#endif /* Y2KBOX_D3D_PERF_H */
