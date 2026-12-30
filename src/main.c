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
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <time.h>

#define LATCH_VK     VK_RCONTROL
#define WATCH_MS     500

/* All user state goes under %APPDATA%\\Latch\\ (writable) so Latch
   works regardless of install location or permissions. These globals
   are filled by build_user_paths() at the top of main(). */
static char g_appdata_dir[MAX_PATH];
static char LAYOUT_FILE[MAX_PATH];
static char CALIB_FILE[MAX_PATH];
static char ENABLED_FILE[MAX_PATH];
static char HEARTBEAT_FILE[MAX_PATH];
static char CALIBSTATE_FILE[MAX_PATH];
static char TRIGGER_FILE[MAX_PATH];
static char LOG_FILE[MAX_PATH];

static void build_user_paths(void)
{
    char base[MAX_PATH] = "";
    if (SHGetFolderPathA(NULL, CSIDL_APPDATA, NULL, 0, base) == S_OK) {
        size_t n = strlen(base);
        _snprintf_s(base + n, MAX_PATH - n, _TRUNCATE, "\\Latch");
        CreateDirectoryA(base, NULL);
    } else {
        GetModuleFileNameA(NULL, base, MAX_PATH);
        PathRemoveFileSpecA(base);
    }
    strcpy_s(g_appdata_dir, MAX_PATH, base);
    _snprintf_s(LAYOUT_FILE,     MAX_PATH, _TRUNCATE, "%s\\latch_layout.cfg",      base);
    _snprintf_s(CALIB_FILE,      MAX_PATH, _TRUNCATE, "%s\\latch_calibration.cfg", base);
    _snprintf_s(ENABLED_FILE,    MAX_PATH, _TRUNCATE, "%s\\latch_enabled.cfg",     base);
    _snprintf_s(HEARTBEAT_FILE,  MAX_PATH, _TRUNCATE, "%s\\latch_heartbeat.cfg",   base);
    _snprintf_s(CALIBSTATE_FILE, MAX_PATH, _TRUNCATE, "%s\\latch_calib_state.cfg", base);
    _snprintf_s(TRIGGER_FILE,    MAX_PATH, _TRUNCATE, "%s\\latch_calibrate.trigger", base);
    _snprintf_s(LOG_FILE,        MAX_PATH, _TRUNCATE, "%s\\latch.log",             base);
}


/* ---------- tray icon ---------- */

#define WM_LATCH_TRAY   (WM_APP + 1)
#define WM_LATCH_CALIB  (WM_APP + 2)
#define IDM_SETTINGS    1001
#define IDM_AUTOSTART   1002
#define IDM_QUIT        1003
#define RUN_KEY_PATH    L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"
#define RUN_VALUE       L"Latch"

static NOTIFYICONDATAW g_nid = { 0 };
static HWND g_hwnd = NULL;

static int autostart_enabled(void)
{
    HKEY k;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, RUN_KEY_PATH, 0, KEY_READ, &k) != ERROR_SUCCESS)
        return 0;
    LONG r = RegQueryValueExW(k, RUN_VALUE, NULL, NULL, NULL, NULL);
    RegCloseKey(k);
    return r == ERROR_SUCCESS;
}

static void autostart_set(int enable)
{
    HKEY k;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, RUN_KEY_PATH, 0, KEY_SET_VALUE, &k) != ERROR_SUCCESS)
        return;
    if (enable) {
        wchar_t path[MAX_PATH], quoted[MAX_PATH + 2];
        GetModuleFileNameW(NULL, path, MAX_PATH);
        wsprintfW(quoted, L"\"%s\"", path);
        RegSetValueExW(k, RUN_VALUE, 0, REG_SZ, (const BYTE *)quoted,
                       (DWORD)((wcslen(quoted) + 1) * sizeof(wchar_t)));
    } else {
        RegDeleteValueW(k, RUN_VALUE);
    }
    RegCloseKey(k);
}

/* Launch the settings UI. Tries same folder first (installed layout),
   then ..\settings-host\ (dev layout). */
static void launch_settings(HWND hwnd)
{
    wchar_t dir[MAX_PATH];
    GetModuleFileNameW(NULL, dir, MAX_PATH);
    PathRemoveFileSpecW(dir);

    wchar_t cand[MAX_PATH];
    wsprintfW(cand, L"%s\\latch-settings.exe", dir);
    if (GetFileAttributesW(cand) == INVALID_FILE_ATTRIBUTES) {
        wsprintfW(cand, L"%s\\..\\settings-host\\latch-settings.exe", dir);
    }
    ShellExecuteW(hwnd, L"open", cand, NULL, NULL, SW_SHOW);
}

static void show_tray_menu(HWND hwnd)
{
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, IDM_SETTINGS, L"Open Settings");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    UINT f = MF_STRING;
    if (autostart_enabled()) f |= MF_CHECKED;
    AppendMenuW(m, f, IDM_AUTOSTART, L"Start on boot");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, IDM_QUIT, L"Quit Latch");

    POINT pt; GetCursorPos(&pt);
    SetForegroundWindow(hwnd);
    TrackPopupMenu(m, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, 0, hwnd, NULL);
    PostMessage(hwnd, WM_NULL, 0, 0);
    DestroyMenu(m);
}

static void add_tray_icon(HWND hwnd)
{
    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd   = hwnd;
    g_nid.uID    = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_LATCH_TRAY;
    g_nid.hIcon  = LoadIconW(NULL, IDI_APPLICATION);  /* TODO: ship a real .ico */
    wcscpy_s(g_nid.szTip, 128, L"Latch");
    Shell_NotifyIconW(NIM_ADD, &g_nid);
}

static void remove_tray_icon(void)
{
    Shell_NotifyIconW(NIM_DELETE, &g_nid);
}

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

static volatile LONG g_calib_requested = 0;
static volatile LONG g_enabled = 1;

static void load_enabled_file(void)
{
    FILE *f = fopen(ENABLED_FILE, "r");
    if (!f) { InterlockedExchange(&g_enabled, 1); return; }
    char buf[16] = {0};
    fread(buf, 1, sizeof(buf)-1, f);
    fclose(f);
    int on = !(buf[0] == '0' || buf[0] == 'f' || buf[0] == 'F');
    InterlockedExchange(&g_enabled, on ? 1 : 0);
}


/* Write current calibration step to a file so the settings UI can poll
   for live progress. idle = file absent or step=-1. done = step=4. */
static void write_calib_state_file(void)
{
    LatchCalibStep s = latch_calib_step();
    int step = -1;
    const char *corner = "idle";
    switch (s) {
        case LATCH_CALIB_WAIT_TL: case LATCH_CALIB_LIFT_TL: step = 0; corner = "TL"; break;
        case LATCH_CALIB_WAIT_TR: case LATCH_CALIB_LIFT_TR: step = 1; corner = "TR"; break;
        case LATCH_CALIB_WAIT_BL: case LATCH_CALIB_LIFT_BL: step = 2; corner = "BL"; break;
        case LATCH_CALIB_WAIT_BR: case LATCH_CALIB_LIFT_BR: step = 3; corner = "BR"; break;
        case LATCH_CALIB_DONE:                              step = 4; corner = "done"; break;
        default: break;
    }
    FILE *f = fopen(CALIBSTATE_FILE, "w");
    if (!f) return;
    fprintf(f, "step=%d\ncorner=%s\n", step, corner);
    fclose(f);
}

static DWORD WINAPI layout_watcher(LPVOID arg)
{
    (void)arg;
    __int64 last_layout  = file_mtime(LAYOUT_FILE);
    __int64 last_enabled = file_mtime(ENABLED_FILE);
    load_enabled_file();
    int heartbeat_counter = 0;

    while (!InterlockedCompareExchange(&g_watcher_stop, 0, 0)) {
        Sleep(WATCH_MS);

        __int64 now = file_mtime(LAYOUT_FILE);
        if (now != 0 && now != last_layout) {
            LatchLayoutConfig c;
            if (latch_layout_load_file(LAYOUT_FILE, &c)) {
                EnterCriticalSection(&g_state_lock);
                g_layout = c;
                LeaveCriticalSection(&g_state_lock);
                printf("[reload] layout changed\n");
                fflush(stdout);
            }
            last_layout = now;
        }

        __int64 enow = file_mtime(ENABLED_FILE);
        if (enow != last_enabled) {
            load_enabled_file();
            int v = InterlockedCompareExchange(&g_enabled, 0, 0);
            printf("[reload] enabled = %d\n", v);
            fflush(stdout);
            last_enabled = enow;
        }

        /* Calibration trigger file: delete it and ask the main
           thread to enter calibration immediately (no touch required). */
        if (file_mtime(TRIGGER_FILE) != 0) {
            DeleteFileA(TRIGGER_FILE);
            if (g_hwnd) PostMessageW(g_hwnd, WM_LATCH_CALIB, 0, 0);
            printf("[trigger] calibration requested by settings UI\n");
            fflush(stdout);
        }

        /* Heartbeat: touch the file every ~1s so the settings UI can tell
           whether the core is actually running. */
        if (++heartbeat_counter * WATCH_MS >= 1000) {
            heartbeat_counter = 0;
            FILE *hf = fopen(HEARTBEAT_FILE, "w");
            if (hf) { fputc('1', hf); fclose(hf); }
        }
    }
    DeleteFileA(HEARTBEAT_FILE);  /* clean up on graceful shutdown */
    return 0;
}

/* ---------- calibration flow ---------- */

static void enter_calibration(void)
{
    g_in_calib = 1;
    latch_hooks_set_force_freeze(1);
    latch_calib_start();
    write_calib_state_file();
    printf("\n=== CALIBRATION ===\n%s\n", latch_calib_prompt());
    fflush(stdout);
}

static void finish_calibration(void)
{
    EnterCriticalSection(&g_state_lock);
    g_bounds = latch_calib_result();
    LeaveCriticalSection(&g_state_lock);

    write_calib_state_file();   /* writes step=4 corner=done */
    g_in_calib = 0;
    latch_hooks_set_force_freeze(0);
    printf("\n[CALIBRATED]  x:%d..%d  y:%d..%d\n",
           g_bounds.min_x, g_bounds.max_x,
           g_bounds.min_y, g_bounds.max_y);
    if (latch_calib_save_file(CALIB_FILE, g_bounds)) {
        printf("Saved to %s\n", CALIB_FILE);
    }
    fflush(stdout);
    /* Clean up the state file after a short delay -- let the UI read
       the "done" state at least once. We just leave it; the UI treats
       step=4/corner=done as "finished" and stops polling. */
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

    /* If disabled via the settings UI, do nothing. */
    if (!InterlockedCompareExchange(&g_enabled, 0, 0)) return;

    if (g_in_calib) {
        if (latch_calib_feed(cs, n)) {
            write_calib_state_file();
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

    /* Fresh touch-down: lock in the cell under the finger right now.
       Equal thirds of the HID bounds -- works on any trackpad size. */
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
    } else if (act == LATCH_ACTION_CUSTOM_SHORTCUT) {
        EnterCriticalSection(&g_state_lock);
        char spec[64];
        strcpy_s(spec, sizeof(spec), g_layout.custom_keys[gc]);
        LeaveCriticalSection(&g_state_lock);
        printf("  %s -> keys:%s\n", latch_grid_name(gc), spec);
        latch_action_fire_shortcut(spec);
    } else {
        printf("  %s -> %s\n", latch_grid_name(gc), latch_action_name(act));
        latch_action_fire(act);
    }
    fflush(stdout);
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg,
                                 WPARAM wParam, LPARAM lParam)
{
    switch (msg) {
        case WM_INPUT:
            latch_input_handle_wm_input((HRAWINPUT)lParam);
            return 0;

        case WM_LATCH_CALIB:
            if (!g_in_calib) enter_calibration();
            return 0;

        case WM_LATCH_TRAY:
            if (LOWORD(lParam) == WM_RBUTTONUP || LOWORD(lParam) == WM_CONTEXTMENU) {
                show_tray_menu(hwnd);
            } else if (LOWORD(lParam) == WM_LBUTTONDBLCLK) {
                launch_settings(hwnd);
            }
            return 0;

        case WM_COMMAND:
            switch (LOWORD(wParam)) {
                case IDM_SETTINGS:  launch_settings(hwnd);       return 0;
                case IDM_AUTOSTART: autostart_set(!autostart_enabled()); return 0;
                case IDM_QUIT:      PostQuitMessage(0);          return 0;
            }
            break;

        case WM_DESTROY:
            remove_tray_icon();
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int main(void)
{
    /* Build %APPDATA%\Latch\* paths and ensure the folder exists.
       These paths are used for every cfg / log / trigger file. */
    build_user_paths();

    /* Single-instance check. If another latch.exe is already running
       (likely from Start Menu / auto-start), just open the settings
       window for the user and exit. */
    HANDLE instance_mutex = CreateMutexW(NULL, FALSE, L"LatchSingleInstance_v1");
    if (instance_mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        launch_settings(NULL);
        CloseHandle(instance_mutex);
        return 0;
    }

    /* Redirect stdout/stderr to the log file in %APPDATA%\Latch\ so
       we have output even though we're a windowless app. */
    FILE *lf = NULL;
    (void)freopen_s(&lf, LOG_FILE, "a", stdout);
    (void)freopen_s(&lf, LOG_FILE, "a", stderr);
    printf("\n--- latch started at %lld ---\n", (long long)time(NULL));
    fflush(stdout);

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

    g_hwnd = hwnd;
    add_tray_icon(hwnd);

    int first_run = 0;
    if (!latch_layout_load_file(LAYOUT_FILE, &g_layout)) {
        g_layout = latch_layout_defaults();
        latch_layout_save_file(LAYOUT_FILE, &g_layout);
        first_run = 1;
    }
    latch_calib_load_file(CALIB_FILE, &g_bounds);

    if (latch_input_init(hwnd, on_touch, NULL)) {
        fprintf(stderr, "input init failed\n"); return 1;
    }
    if (latch_hooks_init(LATCH_VK, on_state_change, NULL)) {
        fprintf(stderr, "hooks init failed\n");
        latch_input_shutdown(); return 1;
    }

    /* Fall back to the touchpad's own HID logical bounds when the user
       hasn't explicitly fine-tuned yet. These are what Windows itself
       uses for the cursor -- they're accurate, no user interaction
       required, and they work out of the box on first install. */
    if (!g_bounds.known) {
        LatchBounds hid = latch_input_logical_bounds();
        if (hid.max_x > hid.min_x && hid.max_y > hid.min_y) {
            g_bounds = hid;
            g_bounds.known = 1;
            printf("[bounds] using HID logical bounds (no fine-tune needed): "
                   "x:%d..%d y:%d..%d\n",
                   g_bounds.min_x, g_bounds.max_x,
                   g_bounds.min_y, g_bounds.max_y);
        }
    }

    /* Start the config watcher. */
    g_watcher_thread = CreateThread(NULL, 0, layout_watcher, NULL, 0, NULL);

    /* First-launch UX: show the settings window automatically so the
       user can see what they installed. Latch stays in the tray after
       the window closes; only "Quit" from the tray stops the core. */
    if (first_run) {
        launch_settings(hwnd);
    }

    printf("Latch -- Phase 4b (core only, no UI yet)\n");
    printf("Watching %s for changes (reload every %dms).\n", LAYOUT_FILE, WATCH_MS);
    if (g_bounds.known) {
        printf("Bounds: x:%d..%d  y:%d..%d\n",
               g_bounds.min_x, g_bounds.max_x,
               g_bounds.min_y, g_bounds.max_y);
    } else {
        printf("No bounds available (HID descriptor missing physical info).\n");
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
