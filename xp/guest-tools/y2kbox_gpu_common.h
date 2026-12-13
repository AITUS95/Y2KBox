/*
 * Shared GPU compatibility profile definitions and Ring-3 VMPort GuestRPC
 * client for Y2KBox Windows XP Guest Tools.
 *
 * Targets 32-bit Windows XP (i686) with zero non-inbox runtime dependencies.
 */

#ifndef Y2KBOX_GPU_COMMON_H
#define Y2KBOX_GPU_COMMON_H

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0501
#endif
#ifndef WINVER
#define WINVER 0x0501
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <string.h>

#define Y2KBOX_VMWARE_VENDOR_ID 0x15ADu
#define Y2KBOX_VMWARE_DEVICE_ID 0x0405u

typedef enum {
    Y2KBOX_PROFILE_NATIVE = 0,
    Y2KBOX_PROFILE_NVIDIA_6800GT = 1,
    Y2KBOX_PROFILE_ATI_X800XT = 2,
} Y2KBoxGpuProfileId;

typedef struct {
    Y2KBoxGpuProfileId id;
    const char *key;
    const char *description;
    const char *driver;
    const char *pnp_device_id;
    DWORD vendor_id;
    DWORD device_id;
    DWORD subsys_id;
    DWORD revision;
    DWORD ver_high; /* MAKELONG(minor, major) */
    DWORD ver_low;  /* MAKELONG(build, subminor) */
    GUID device_guid;
} Y2KBoxGpuProfile;

static const Y2KBoxGpuProfile g_y2kbox_gpu_profiles[] = {
    {
        Y2KBOX_PROFILE_NATIVE,
        "native",
        "VMware SVGA II",
        "vmx_fb.dll",
        "PCI\\VEN_15AD&DEV_0405&SUBSYS_040515AD&REV_00",
        0x15ADu,
        0x0405u,
        0x040515ADu,
        0x00u,
        ((12u << 16) | 1u),
        ((8u << 16) | 0u),
        { 0xD7B71B4Du, 0x4745u, 0x11CFu, { 0x1D, 0x76, 0x0D, 0x24, 0xAE, 0xC2, 0xC1, 0x35 } }
    },
    {
        /*
         * NVIDIA GeForce 6800 GT (NV40, SM 3.0) with ForceWare 66.93
         * (6.14.10.6693). Recognized as a high-tier SM 3.0 hardware card
         * across 2003-2008 XP games (e.g. The Sims 2 Video Cards.sgr 0x0045,
         * passing driverBuild > 6176 without NV3x shader-disable workarounds).
         */
        Y2KBOX_PROFILE_NVIDIA_6800GT,
        "nvidia-6800gt",
        "NVIDIA GeForce 6800 GT",
        "nv4_disp.dll",
        "PCI\\VEN_10DE&DEV_0045&SUBSYS_004510DE&REV_A1",
        0x10DEu,
        0x0045u,
        0x004510DEu,
        0xA1u,
        ((6u << 16) | 14u),
        ((10u << 16) | 6693u),
        { 0xD7B71E3Eu, 0x4305u, 0x11CFu, { 0x59, 0x62, 0x0D, 0x24, 0x00, 0xC2, 0xCB, 0x35 } }
    },
    {
        /*
         * ATI Radeon X800 XT (R420) with Catalyst 5.2 (6.14.10.6517).
         */
        Y2KBOX_PROFILE_ATI_X800XT,
        "ati-x800xt",
        "RADEON X800 XT",
        "ati2dvag.dll",
        "PCI\\VEN_1002&DEV_4A4B&SUBSYS_4A4B1002&REV_00",
        0x1002u,
        0x4A4Bu,
        0x4A4B1002u,
        0x00u,
        ((6u << 16) | 14u),
        ((10u << 16) | 6517u),
        { 0xD7B71EE2u, 0x090Bu, 0x11CFu, { 0x59, 0x62, 0x0D, 0x24, 0xA1, 0xC2, 0xCB, 0x35 } }
    }
};

static inline const Y2KBoxGpuProfile *y2kbox_profile_by_id(Y2KBoxGpuProfileId id)
{
    size_t i;
    for (i = 0; i < sizeof(g_y2kbox_gpu_profiles) / sizeof(g_y2kbox_gpu_profiles[0]); i++) {
        if (g_y2kbox_gpu_profiles[i].id == id) {
            return &g_y2kbox_gpu_profiles[i];
        }
    }
    return &g_y2kbox_gpu_profiles[0];
}

static inline int y2kbox_ascii_tolower(int c)
{
    if (c >= 'A' && c <= 'Z') {
        return c - 'A' + 'a';
    }
    return c;
}

static inline int y2kbox_stricmp_ascii(const char *a, const char *b)
{
    if (!a || !b) {
        return a == b ? 0 : (a ? 1 : -1);
    }
    while (*a && *b) {
        int ca = y2kbox_ascii_tolower((unsigned char)*a);
        int cb = y2kbox_ascii_tolower((unsigned char)*b);
        if (ca != cb) {
            return ca - cb;
        }
        a++;
        b++;
    }
    return y2kbox_ascii_tolower((unsigned char)*a) -
           y2kbox_ascii_tolower((unsigned char)*b);
}

static inline int y2kbox_contains_ci_ascii(const char *haystack, const char *needle)
{
    size_t nlen;
    if (!haystack || !needle || !needle[0]) {
        return 0;
    }
    nlen = strlen(needle);
    for (; *haystack; haystack++) {
        size_t i = 0;
        while (i < nlen && haystack[i] &&
               y2kbox_ascii_tolower((unsigned char)haystack[i]) ==
               y2kbox_ascii_tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nlen) {
            return 1;
        }
    }
    return 0;
}

static inline Y2KBoxGpuProfileId y2kbox_parse_profile_key(const char *key)
{
    if (!key) {
        return Y2KBOX_PROFILE_NVIDIA_6800GT;
    }
    if (y2kbox_stricmp_ascii(key, "native") == 0) {
        return Y2KBOX_PROFILE_NATIVE;
    }
    if (y2kbox_stricmp_ascii(key, "ati-x800xt") == 0) {
        return Y2KBOX_PROFILE_ATI_X800XT;
    }
    if (y2kbox_stricmp_ascii(key, "nvidia-6800gt") == 0) {
        return Y2KBOX_PROFILE_NVIDIA_6800GT;
    }
    return Y2KBOX_PROFILE_NVIDIA_6800GT;
}

/* --- Ring-3 VMPort GuestRPC client (matches hw/i386/vmport.c) --- */

#define Y2KBOX_VMPORT_MAGIC               0x564D5868u
#define Y2KBOX_VMPORT_PORT                0x5658u
#define Y2KBOX_VMPORT_CMD_MESSAGE         30u
#define Y2KBOX_VMPORT_RPCI_PROTOCOL       0x49435052u
#define Y2KBOX_VMPORT_RPCI_COOKIE_FLAG    0x80000000u

#define Y2KBOX_RPCI_OPEN                  0u
#define Y2KBOX_RPCI_SENDSIZE              1u
#define Y2KBOX_RPCI_SENDPAYLOAD           2u
#define Y2KBOX_RPCI_RECVSIZE              3u
#define Y2KBOX_RPCI_RECVPAYLOAD           4u
#define Y2KBOX_RPCI_RECVSTATUS            5u
#define Y2KBOX_RPCI_CLOSE                 6u

#define Y2KBOX_RPCI_SUCCESS               0x0001u
#define Y2KBOX_RPCI_DORECV                0x0002u

typedef struct {
    DWORD eax;
    DWORD ebx;
    DWORD ecx;
    DWORD edx;
    DWORD esi;
    DWORD edi;
} Y2KBoxVmportRegs;

static volatile LONG g_y2kbox_vmport_faulted = 0;

static LONG WINAPI y2kbox_vmport_veh(EXCEPTION_POINTERS *ep)
{
    if (ep && ep->ExceptionRecord &&
        ep->ExceptionRecord->ExceptionCode == EXCEPTION_PRIV_INSTRUCTION) {
        const unsigned char *ip = (const unsigned char *)(uintptr_t)ep->ContextRecord->Eip;
        if (ip && *ip == 0xEDu) { /* in eax, dx */
            g_y2kbox_vmport_faulted = 1;
            ep->ContextRecord->Eip += 1;
            ep->ContextRecord->Eax = 0;
            ep->ContextRecord->Ecx = 0;
            return EXCEPTION_CONTINUE_EXECUTION;
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

static __attribute__((noinline)) int y2kbox_vmport_call(Y2KBoxVmportRegs *r)
{
    PVOID veh = AddVectoredExceptionHandler(1, y2kbox_vmport_veh);
    DWORD dummy_eax;
    g_y2kbox_vmport_faulted = 0;

    __asm__ __volatile__ (
        "pushl %%ebp\n\t"
        "pushl %%ebx\n\t"
        "pushl %%esi\n\t"
        "pushl %%edi\n\t"
        "movl  %%eax, %%ebp\n\t"
        "movl   0(%%ebp), %%eax\n\t"
        "movl   4(%%ebp), %%ebx\n\t"
        "movl   8(%%ebp), %%ecx\n\t"
        "movl  12(%%ebp), %%edx\n\t"
        "movl  16(%%ebp), %%esi\n\t"
        "movl  20(%%ebp), %%edi\n\t"
        "in    %%dx, %%eax\n\t"
        "movl  %%eax,  0(%%ebp)\n\t"
        "movl  %%ebx,  4(%%ebp)\n\t"
        "movl  %%ecx,  8(%%ebp)\n\t"
        "movl  %%edx, 12(%%ebp)\n\t"
        "movl  %%esi, 16(%%ebp)\n\t"
        "movl  %%edi, 20(%%ebp)\n\t"
        "popl  %%edi\n\t"
        "popl  %%esi\n\t"
        "popl  %%ebx\n\t"
        "popl  %%ebp\n\t"
        : "=a"(dummy_eax)
        : "0"(r)
        : "ecx", "edx", "memory"
    );
    (void)dummy_eax;

    if (veh) {
        RemoveVectoredExceptionHandler(veh);
    }
    return !g_y2kbox_vmport_faulted;
}

/*
 * Sends a single VMware RPCI command over port 0x5658 and copies the reply
 * string into out_buf. Returns 1 on success, 0 if VMPort/RPCI is unavailable.
 */
static inline int y2kbox_vmport_rpci(const char *cmd, char *out_buf, size_t out_cap)
{
    Y2KBoxVmportRegs r;
    DWORD channel_id;
    DWORD cookie_lo;
    DWORD cookie_hi;
    DWORD cmd_len;
    DWORD reply_len;
    DWORD pos;
    int ok = 0;

    if (!cmd || !out_buf || out_cap < 2) {
        return 0;
    }
    out_buf[0] = '\0';

    /* 1. Open RPCI channel */
    memset(&r, 0, sizeof(r));
    r.eax = Y2KBOX_VMPORT_MAGIC;
    r.ebx = Y2KBOX_VMPORT_RPCI_PROTOCOL | Y2KBOX_VMPORT_RPCI_COOKIE_FLAG;
    r.ecx = (Y2KBOX_RPCI_OPEN << 16) | Y2KBOX_VMPORT_CMD_MESSAGE;
    r.edx = Y2KBOX_VMPORT_PORT;
    if (!y2kbox_vmport_call(&r) || (((r.ecx >> 16) & Y2KBOX_RPCI_SUCCESS) == 0)) {
        return 0;
    }

    channel_id = (r.edx >> 16) & 0xFFFFu;
    cookie_lo = r.edi & 0xFFFFu;
    cookie_hi = r.esi & 0xFFFFu;

    /* 2. Send request size */
    cmd_len = (DWORD)strlen(cmd);
    r.eax = Y2KBOX_VMPORT_MAGIC;
    r.ebx = cmd_len;
    r.ecx = (Y2KBOX_RPCI_SENDSIZE << 16) | Y2KBOX_VMPORT_CMD_MESSAGE;
    r.edx = (channel_id << 16) | Y2KBOX_VMPORT_PORT;
    r.esi = cookie_hi;
    r.edi = cookie_lo;
    if (!y2kbox_vmport_call(&r) || (((r.ecx >> 16) & Y2KBOX_RPCI_SUCCESS) == 0)) {
        goto close_chan;
    }

    /* 3. Send request payload (4 bytes per call) */
    for (pos = 0; pos < cmd_len; pos += 4) {
        DWORD chunk = 0;
        DWORD i;
        for (i = 0; i < 4 && (pos + i) < cmd_len; i++) {
            chunk |= ((DWORD)(unsigned char)cmd[pos + i]) << (i * 8);
        }
        r.eax = Y2KBOX_VMPORT_MAGIC;
        r.ebx = chunk;
        r.ecx = (Y2KBOX_RPCI_SENDPAYLOAD << 16) | Y2KBOX_VMPORT_CMD_MESSAGE;
        r.edx = (channel_id << 16) | Y2KBOX_VMPORT_PORT;
        r.esi = cookie_hi;
        r.edi = cookie_lo;
        if (!y2kbox_vmport_call(&r) || (((r.ecx >> 16) & Y2KBOX_RPCI_SUCCESS) == 0)) {
            goto close_chan;
        }
    }

    /* 4. Receive reply size */
    r.eax = Y2KBOX_VMPORT_MAGIC;
    r.ebx = 0;
    r.ecx = (Y2KBOX_RPCI_RECVSIZE << 16) | Y2KBOX_VMPORT_CMD_MESSAGE;
    r.edx = (channel_id << 16) | Y2KBOX_VMPORT_PORT;
    r.esi = cookie_hi;
    r.edi = cookie_lo;
    if (!y2kbox_vmport_call(&r) ||
        (((r.ecx >> 16) & (Y2KBOX_RPCI_SUCCESS | Y2KBOX_RPCI_DORECV)) !=
         (Y2KBOX_RPCI_SUCCESS | Y2KBOX_RPCI_DORECV))) {
        goto close_chan;
    }
    reply_len = r.ebx;

    /* 5. Receive reply payload (4 bytes per call) */
    for (pos = 0; pos < reply_len; pos += 4) {
        DWORD i;
        r.eax = Y2KBOX_VMPORT_MAGIC;
        r.ebx = Y2KBOX_RPCI_SUCCESS;
        r.ecx = (Y2KBOX_RPCI_RECVPAYLOAD << 16) | Y2KBOX_VMPORT_CMD_MESSAGE;
        r.edx = (channel_id << 16) | Y2KBOX_VMPORT_PORT;
        r.esi = cookie_hi;
        r.edi = cookie_lo;
        if (!y2kbox_vmport_call(&r) || (((r.ecx >> 16) & Y2KBOX_RPCI_SUCCESS) == 0)) {
            goto close_chan;
        }
        for (i = 0; i < 4 && (pos + i) < reply_len; i++) {
            if ((pos + i) + 1 < out_cap) {
                out_buf[pos + i] = (char)((r.ebx >> (i * 8)) & 0xFFu);
            }
        }
    }
    out_buf[(reply_len < out_cap - 1) ? reply_len : (out_cap - 1)] = '\0';

    /* 6. Acknowledge reply */
    r.eax = Y2KBOX_VMPORT_MAGIC;
    r.ebx = Y2KBOX_RPCI_SUCCESS;
    r.ecx = (Y2KBOX_RPCI_RECVSTATUS << 16) | Y2KBOX_VMPORT_CMD_MESSAGE;
    r.edx = (channel_id << 16) | Y2KBOX_VMPORT_PORT;
    r.esi = cookie_hi;
    r.edi = cookie_lo;
    y2kbox_vmport_call(&r);
    ok = 1;

close_chan:
    r.eax = Y2KBOX_VMPORT_MAGIC;
    r.ebx = 0;
    r.ecx = (Y2KBOX_RPCI_CLOSE << 16) | Y2KBOX_VMPORT_CMD_MESSAGE;
    r.edx = (channel_id << 16) | Y2KBOX_VMPORT_PORT;
    r.esi = cookie_hi;
    r.edi = cookie_lo;
    y2kbox_vmport_call(&r);
    return ok;
}

static inline int y2kbox_query_host_gpu_profile(Y2KBoxGpuProfileId *out_id)
{
    char reply[128];
    if (!y2kbox_vmport_rpci("info-get guestinfo.y2kbox.gpu_identity",
                            reply, sizeof(reply))) {
        return 0;
    }
    if (reply[0] == '1' && reply[1] == ' ') {
        *out_id = y2kbox_parse_profile_key(reply + 2);
        return 1;
    }
    return 0;
}

#endif /* Y2KBOX_GPU_COMMON_H */
