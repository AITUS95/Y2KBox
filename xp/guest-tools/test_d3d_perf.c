/* Standalone MinGW test: compile this file and run the resulting EXE on XP or Wine. */
#include <limits.h>
#include <stdio.h>
#include "y2kbox_d3d_perf.c"

static unsigned rpc_calls, patch_calls;
static char last_rpc[256];

void y2kbox_patch_vtable_slot(void *obj, size_t slot, void *hook, void **orig)
{
    (void)obj; (void)slot; (void)hook; (void)orig;
    patch_calls++;
}

int y2kbox_vmport_rpci(const char *cmd, char *out, size_t cap)
{
    rpc_calls++;
    y2kbox_copy_str(last_rpc, sizeof(last_rpc), cmd);
    y2kbox_copy_str(out, cap, "1 0");
    return 1;
}

static HRESULT WINAPI fake_buffer_lock(void *self, UINT off, UINT size,
                                       void **data, DWORD flags)
{
    (void)self; (void)off; (void)size; (void)data; (void)flags;
    return E_FAIL;
}

static HRESULT WINAPI fake_texture_lock(void *self, UINT level, void *lr,
                                        const RECT *rect, DWORD flags)
{
    (void)self; (void)level; (void)lr; (void)rect; (void)flags;
    return S_OK;
}

static HRESULT WINAPI fake_surface_lock(void *self, void *lr,
                                        const RECT *rect, DWORD flags)
{
    (void)self; (void)lr; (void)rect; (void)flags;
    return S_OK;
}

static DWORD WINAPI producer(void *arg)
{
    unsigned i;
    (void)arg;
    for (i = 0; i < 10000; i++) {
        add_lock(123, 1, 0, Y2K_LOCK_VB, Y2K_D3DLOCK_DISCARD);
    }
    return 0;
}

int main(void)
{
    char objects[8193];
    void *first = &objects[0], *collision = &objects[8192];
    HANDLE threads[4];
    unsigned long long count = 0, cycles = 0;
    Y2KLockBucket max[2][Y2K_LOCK_TYPES][Y2K_LOCK_FLAGS] = {{{{0}}}};
    unsigned i;
    DWORD wait;

    y2kbox_d3d_perf_attach_d3d8(first);
    if (patch_calls || g_enabled_state != 1) {
        return 1;
    }
    note_resource(first, K_VB8, 1);
    note_resource(collision, K_VB8, 1);
    note_resource(first, K_VB8, 0);
    if (res_is_tracked(first) || !res_is_tracked(collision)) {
        return 2;
    }
    g_orig_hook_VB8Lock = (void *)fake_buffer_lock;
    g_orig_hook_IB9Lock = (void *)fake_buffer_lock;
    g_orig_hook_Tex9Lock = (void *)fake_texture_lock;
    g_orig_hook_Surf8Lock = (void *)fake_surface_lock;
    if (hook_VB8Lock(first, 0, 0, NULL, Y2K_D3DLOCK_DISCARD) != E_FAIL ||
        hook_IB9Lock(first, 0, 0, NULL, Y2K_D3DLOCK_NOOVERWRITE) != E_FAIL ||
        hook_Tex9Lock(first, 0, NULL, NULL,
                      Y2K_D3DLOCK_DISCARD | Y2K_D3DLOCK_NOOVERWRITE) != S_OK ||
        hook_Surf8Lock(first, NULL, NULL, 0) != S_OK ||
        g_lock_breakdown[0][Y2K_LOCK_VB][Y2K_LOCK_DISCARD].count != 1 ||
        g_lock_breakdown[1][Y2K_LOCK_IB][Y2K_LOCK_NOOVERWRITE].count != 1 ||
        g_lock_breakdown[1][Y2K_LOCK_SURFACE][Y2K_LOCK_BOTH].count != 1 ||
        g_lock_breakdown[0][Y2K_LOCK_SURFACE][Y2K_LOCK_OTHER].count != 1 ||
        g_locks != 0) {
        return 3;
    }
    memset(g_lock_breakdown, 0, sizeof(g_lock_breakdown));
    for (i = 0; i < 4; i++) {
        threads[i] = CreateThread(NULL, 0, producer, NULL, 0, NULL);
        if (!threads[i]) {
            return 4;
        }
    }
    while ((wait = WaitForMultipleObjects(4, threads, TRUE, 0)) == WAIT_TIMEOUT) {
        stat_lock();
        count += g_lock_breakdown[0][Y2K_LOCK_VB][Y2K_LOCK_DISCARD].count;
        cycles += g_lock_breakdown[0][Y2K_LOCK_VB][Y2K_LOCK_DISCARD].cycles;
        memset(g_lock_breakdown, 0, sizeof(g_lock_breakdown));
        stat_unlock();
        Sleep(0);
    }
    if (wait != WAIT_OBJECT_0) {
        return 5;
    }
    stat_lock();
    count += g_lock_breakdown[0][Y2K_LOCK_VB][Y2K_LOCK_DISCARD].count;
    cycles += g_lock_breakdown[0][Y2K_LOCK_VB][Y2K_LOCK_DISCARD].cycles;
    stat_unlock();
    for (i = 0; i < 4; i++) {
        CloseHandle(threads[i]);
    }
    if (count != 40000 || cycles != 40000 * 123ull) {
        return 6;
    }
    for (i = 0; i < Y2K_LOCK_FLAGS; i++) {
        max[1][Y2K_LOCK_SURFACE][i].count = ULLONG_MAX;
        max[1][Y2K_LOCK_SURFACE][i].cycles = ULLONG_MAX;
    }
    rpc_calls = 0;
    report_lock_breakdown(max, 0xfffffffful);
    if (rpc_calls != 1 || strlen(last_rpc) >= sizeof(last_rpc) ||
        !strstr(last_rpc, "api=9 type=ts") ||
        !strstr(last_rpc, "18446744073709551615/18446744073709551615") ||
        !strstr(last_rpc, "partial=1")) {
        return 7;
    }
    puts("D3D lock breakdown, concurrency, partial coverage and RPC bounds OK");
    return 0;
}
