/*
 * Latch - Phase 4b (core, no UI).
 *
 * Reads touch input, holds state, fires actions. Watches
 * latch_layout.cfg for changes (saved by the settings app) and reloads
 * the layout live.
 *
 * The settings UI is a separate exe (latch-settings.exe) that owns the
 * desktop window. It writes to the same cfg file and the core picks it
 * up without restart.
 */

#include "input.h"
#include "hooks.h"
#include "zones.h"
#include "calib.h"
#include "actions.h"
#include "layout.h"

#include <windows.h>
#include <stdio.h>
#include <sys/stat.h>

#define LATCH_VK     VK_RCONTROL
#define CALIB_FILE   "latch_calibration.cfg"
#define LAYOUT_FILE  "latch_layout.cfg"
#define WATCH_MS     500

/* ---------- state ---------- */

static LatchBounds        g_bounds     = { 0 };
static LatchLayoutConfig  g_layout;
static int                g_in_calib   = 0;
static int                g_press_live = 0;   /* a touch press is in flight; ignore moves */
static CRITICAL_SECTION   g_state_lock;
static volatile LONG      g_watcher_stop = 0;
static HANDLE             g_watcher_thread = NULL;

/* ---------- file-watcher ---------- */

/* Returns mtime in seconds since epoch, or 0 if the file is missing. */
static __int64 file_mtime(const char *path)
{
    struct _stat64 st;
    if (_stat64(path, &st) != 0) return 0;
    return (__int64)st.st_mtime;
}

static DWORD WINAPI layout_watcher(LPVOID arg)
{
    (void)arg;
    __int64 last = file_mtime(LAYOUT_FILE);

    while (!InterlockedCompareExchange(&g_watcher_stop, 0, 0)) {
        Sleep(WATCH_MS);
        __int64 now = file_mtime(LAYOUT_FILE);
        if (now != 0 && now != last) {
            LatchLayoutConfig c;
            if (latch_layout_load_file(LAYOUT_FILE, &c)) {
                EnterCriticalSection(&g_state_lock);
                g_layout = c;
                LeaveCriticalSection(&g_state_lock);
                printf("[reload] layout changed\n");
                fflush(stdout);
            }
            last = now;
        }
    }
    return 0;
}

/* ---------- calibration flow ---------- */

static void enter_calibration(void)
{
    g_in_calib = 1;
    latch_hooks_set_force_freeze(1);
    latch_calib_start();
    printf("\n=== CALIBRATION ===\n%s\n", latch_calib_prompt());
    fflush(stdout);
}

static void finish_calibration(void)
{
    EnterCriticalSection(&g_state_lock);
    g_bounds = latch_calib_result();
    LeaveCriticalSection(&g_state_lock);

    g_in_calib = 0;
    latch_hooks_set_force_freeze(0);
    printf("\n[CALIBRATED]  x:%d..%d  y:%d..%d\n",
           g_bounds.min_x, g_bounds.max_x,
           g_bounds.min_y, g_bounds.max_y);
    if (latch_calib_save_file(CALIB_FILE, g_bounds)) {
        printf("Saved to %s\n", CALIB_FILE);
    }
    fflush(stdout);
}

/* ---------- hook / touch callbacks ---------- */

static void on_state_change(LatchState st, void *user)
{
    (void)user;
    if (st == LATCH_STATE_HELD) {
        if (GetAsyncKeyState(VK_F5) & 0x8000) {
            enter_calibration();
            return;
        }
        g_press_live = 0;
        if (!g_bounds.known) {
            printf("\n[LATCHED]  no calibration -- hold F5+Right Ctrl\n");
        } else {
            printf("\n[LATCHED]\n");
        }
    } else {
        if (!g_in_calib) printf("[IDLE]\n");
        g_press_live = 0;
    }
    fflush(stdout);
}

static void on_touch(const LatchContact *cs, int n, int reported, void *user)
{
    (void)user; (void)reported;

    if (g_in_calib) {
        if (latch_calib_feed(cs, n)) {
            if (latch_calib_step() == LATCH_CALIB_DONE) finish_calibration();
            else {
                const char *p = latch_calib_prompt();
                if (p) { printf("%s\n", p); fflush(stdout); }
            }
        }
        return;
    }

    if (!latch_hooks_is_held() || !g_bounds.known) return;

    const LatchContact *t = NULL;
    for (int i = 0; i < n; ++i) {
        if (cs[i].tip_down) { t = &cs[i]; break; }
    }

    /* All fingers lifted -> end of press, ready for a fresh tap. */
    if (!t) {
        g_press_live = 0;
        return;
    }

    /* Already fired for this press; ignore drag / continued contact. */
    if (g_press_live) return;

    /* Fresh touch-down: lock in the cell under the finger right now. */
    LatchGridCell gc = latch_grid_classify(t->x, t->y,
                                           g_bounds.min_x, g_bounds.max_x,
                                           g_bounds.min_y, g_bounds.max_y);
    if (gc < 0 || gc > 8) return;
    g_press_live = 1;

    EnterCriticalSection(&g_state_lock);
    LatchActionId act = g_layout.cells[gc];
    LeaveCriticalSection(&g_state_lock);

    if (act == LATCH_ACTION_NONE) {
        printf("  %s -> (none)\n", latch_grid_name(gc));
    } else {
        printf("  %s -> %s\n", latch_grid_name(gc), latch_action_name(act));
        latch_action_fire(act);
    }
    fflush(stdout);
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg,
                                 WPARAM wParam, LPARAM lParam)
{
    if (msg == WM_INPUT) {
        latch_input_handle_wm_input((HRAWINPUT)lParam);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int main(void)
{
    InitializeCriticalSection(&g_state_lock);

    WNDCLASSW wc = { 0 };
    wc.lpfnWndProc   = wnd_proc;
    wc.hInstance     = GetModuleHandleW(NULL);
    wc.lpszClassName = L"LatchMain";
    RegisterClassW(&wc);

    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Latch",
                                0, 0, 0, 0, 0,
                                HWND_MESSAGE, NULL, wc.hInstance, NULL);
    if (!hwnd) {
        fprintf(stderr, "CreateWindow failed: %lu\n", GetLastError());
        return 1;
    }

    if (!latch_layout_load_file(LAYOUT_FILE, &g_layout)) {
        g_layout = latch_layout_defaults();
        latch_layout_save_file(LAYOUT_FILE, &g_layout);
    }
    latch_calib_load_file(CALIB_FILE, &g_bounds);

    if (latch_input_init(hwnd, on_touch, NULL)) {
        fprintf(stderr, "input init failed\n"); return 1;
    }
    if (latch_hooks_init(LATCH_VK, on_state_change, NULL)) {
        fprintf(stderr, "hooks init failed\n");
        latch_input_shutdown(); return 1;
    }

    /* Start the config watcher. */
    g_watcher_thread = CreateThread(NULL, 0, layout_watcher, NULL, 0, NULL);

    printf("Latch -- Phase 4b (core only, no UI yet)\n");
    printf("Watching %s for changes (reload every %dms).\n", LAYOUT_FILE, WATCH_MS);
    if (g_bounds.known) {
        printf("Bounds: x:%d..%d  y:%d..%d\n",
               g_bounds.min_x, g_bounds.max_x,
               g_bounds.min_y, g_bounds.max_y);
    } else {
        printf("No calibration. Hold F5+Right Ctrl to calibrate.\n");
    }
    printf("Hold Right Ctrl, tap a grid cell. Ctrl+C to quit.\n");
    fflush(stdout);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    InterlockedExchange(&g_watcher_stop, 1);
    if (g_watcher_thread) {
        WaitForSingleObject(g_watcher_thread, 2000);
        CloseHandle(g_watcher_thread);
    }
    latch_hooks_shutdown();
    latch_input_shutdown();
    DeleteCriticalSection(&g_state_lock);
    return 0;
}
