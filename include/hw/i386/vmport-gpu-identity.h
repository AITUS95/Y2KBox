/*
 * Y2KBox host-to-guest GPU compatibility identity channel over VMPort GuestRPC.
 *
 * Keeps the virtual display hardware on its native VMware SVGA II PCI ID
 * (0x15ad:0x0405) so stock VMware Tools 10.0.12 drivers bind cleanly, while
 * exposing the user-selected compatibility GPU identity to the optional
 * Y2KBox Guest Tools shim via `info-get guestinfo.y2kbox.gpu_identity`.
 */

#ifndef HW_I386_VMPORT_GPU_IDENTITY_H
#define HW_I386_VMPORT_GPU_IDENTITY_H

#ifdef __cplusplus
extern "C" {
#endif

void vmport_set_gpu_identity_profile(const char *profile);
const char *vmport_get_gpu_identity_profile(void);

#ifdef __cplusplus
}
#endif

#endif /* HW_I386_VMPORT_GPU_IDENTITY_H */
