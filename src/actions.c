/*
 * Latch actions module - implementation.
 */

#include "actions.h"

#include <windows.h>
#include <stdio.h>
#include <string.h>

/* Sentinel we stamp on every SendInput event so our own low-level
   hooks can recognize them as "our own" and pass them through without
   flipping latch state. */
#define LATCH_INJECT_MAGIC 0x4C415443   /* 'LATC' */

/* --- key sending helpers --- */

/* Helper: fill a single INPUT entry. */
static void mk(INPUT *in, WORD vk, DWORD flags)
{
    in->type           = INPUT_KEYBOARD;
    in->ki.wVk         = vk;
    in->ki.dwFlags     = flags;
    in->ki.dwExtraInfo = LATCH_INJECT_MAGIC;
}

/* All sends go through here so the user's physical Right Ctrl (the
   latch key) is "released" from Windows' point of view for the duration
   of the keystroke, then re-pressed. Without this, combos like
   Win+Tab are seen by Windows as Ctrl+Win+Tab and silently do nothing.

   Our own LL keyboard hook recognizes LATCH_INJECT_MAGIC in
   dwExtraInfo and passes the events through without flipping latch
   state. */
static void send_clean(const INPUT *events, int n)
{
    INPUT seq[16];
    if (n > 12) return;

    int k = 0;
    /* Release the latch key as far as Windows can tell. */
    mk(&seq[k++], VK_RCONTROL, KEYEVENTF_KEYUP);
    for (int i = 0; i < n; ++i) seq[k++] = events[i];
    /* Re-press the latch key so the user's physical hold is still
       reflected (they're still pressing it). */
    mk(&seq[k++], VK_RCONTROL, 0);

    SendInput(k, seq, sizeof(INPUT));
}

static void tap_vk(WORD vk)
{
    INPUT in[2];
    mk(&in[0], vk, 0);
    mk(&in[1], vk, KEYEVENTF_KEYUP);
    send_clean(in, 2);
}

static void tap_combo(WORD mod, WORD vk)
{
    INPUT in[4];
    mk(&in[0], mod, 0);
    mk(&in[1], vk,  0);
    mk(&in[2], vk,  KEYEVENTF_KEYUP);
    mk(&in[3], mod, KEYEVENTF_KEYUP);
    send_clean(in, 4);
}

static void tap_combo3(WORD m1, WORD m2, WORD vk)
{
    INPUT in[6];
    mk(&in[0], m1, 0);
    mk(&in[1], m2, 0);
    mk(&in[2], vk, 0);
    mk(&in[3], vk, KEYEVENTF_KEYUP);
    mk(&in[4], m2, KEYEVENTF_KEYUP);
    mk(&in[5], m1, KEYEVENTF_KEYUP);
    send_clean(in, 6);
}

static void adjust_brightness(int delta)
{
    /* Run PowerShell via CreateProcessW with -Command so the script runs
       inline, -NoProfile to avoid profile load, and CREATE_NO_WINDOW so
       there's no flicker. Wait briefly to catch non-zero exit codes
       (WmiMonitorBrightness isn't present on every machine). */
    wchar_t cmdline[2048];
    wsprintfW(cmdline,
        L"powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "
        L"\"try { "
        L"$b=(Get-CimInstance -Namespace root/WMI -ClassName WmiMonitorBrightness -ErrorAction Stop).CurrentBrightness; "
        L"$n=[Math]::Max(0,[Math]::Min(100,$b+(%d))); "
        L"(Get-CimInstance -Namespace root/WMI -ClassName WmiMonitorBrightnessMethods).WmiSetBrightness(1,$n) "
        L"} catch { exit 2 }\"",
        delta);

    STARTUPINFOW si = { sizeof(si) };
    si.dwFlags     = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi = { 0 };

    if (!CreateProcessW(NULL, cmdline, NULL, NULL, FALSE,
                        CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        printf("  [brightness] CreateProcess failed: %lu\n", GetLastError());
        fflush(stdout);
        return;
    }

    /* Short wait: if powershell is slow we don't want to block the UI
       thread forever. Most brightness WMI calls complete in <500 ms. */
    DWORD wait = WaitForSingleObject(pi.hProcess, 1500);
    DWORD exit_code = 0;
    if (wait == WAIT_OBJECT_0) {
        GetExitCodeProcess(pi.hProcess, &exit_code);
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    if (wait != WAIT_OBJECT_0) {
        printf("  [brightness] powershell is taking >1.5s (will continue in background)\n");
        fflush(stdout);
    } else if (exit_code == 2) {
        printf("  [brightness] WmiMonitorBrightness not available on this display.\n"
               "              (Common on external monitors or docked laptops.)\n");
        fflush(stdout);
    } else if (exit_code != 0) {
        printf("  [brightness] powershell exited %lu\n", exit_code);
        fflush(stdout);
    }
}

/* --- metadata table: single source of truth for name <-> key <-> id --- */

typedef struct {
    LatchActionId id;
    const char   *key;    /* for the config file */
    const char   *name;   /* for printing */
} ActionMeta;

static const ActionMeta META[] = {
    { LATCH_ACTION_NONE,              "none",              "(none)"       },
    { LATCH_ACTION_MEDIA_PLAY_PAUSE,  "media_play_pause",  "Play/Pause"   },
    { LATCH_ACTION_MEDIA_NEXT,        "media_next",        "Next track"   },
    { LATCH_ACTION_MEDIA_PREV,        "media_prev",        "Prev track"   },
    { LATCH_ACTION_MEDIA_STOP,        "media_stop",        "Stop"         },
    { LATCH_ACTION_VOLUME_UP,         "volume_up",         "Volume +"     },
    { LATCH_ACTION_VOLUME_DOWN,       "volume_down",       "Volume -"     },
    { LATCH_ACTION_VOLUME_MUTE,       "volume_mute",       "Mute"         },
    { LATCH_ACTION_BRIGHTNESS_UP,     "brightness_up",     "Brightness +" },
    { LATCH_ACTION_BRIGHTNESS_DOWN,   "brightness_down",   "Brightness -" },
    { LATCH_ACTION_TASK_VIEW,         "task_view",         "Task View"    },
    { LATCH_ACTION_SHOW_DESKTOP,      "show_desktop",      "Show Desktop" },
    { LATCH_ACTION_DESKTOP_LEFT,      "desktop_left",      "Desktop Left" },
    { LATCH_ACTION_DESKTOP_RIGHT,     "desktop_right",     "Desktop Right"},
    { LATCH_ACTION_COPY,              "copy",              "Copy"         },
    { LATCH_ACTION_PASTE,             "paste",             "Paste"        },
    { LATCH_ACTION_CUT,               "cut",               "Cut"          },
};
static const int META_COUNT = sizeof(META) / sizeof(META[0]);

const char *latch_action_name(LatchActionId a)
{
    for (int i = 0; i < META_COUNT; ++i) {
        if (META[i].id == a) return META[i].name;
    }
    return "(unknown)";
}

const char *latch_action_key(LatchActionId a)
{
    for (int i = 0; i < META_COUNT; ++i) {
        if (META[i].id == a) return META[i].key;
    }
    return "none";
}

LatchActionId latch_action_from_key(const char *key)
{
    if (!key) return LATCH_ACTION_NONE;
    for (int i = 0; i < META_COUNT; ++i) {
        if (_stricmp(META[i].key, key) == 0) return META[i].id;
    }
    return LATCH_ACTION_NONE;
}

void latch_action_fire(LatchActionId a)
{
    switch (a) {
        case LATCH_ACTION_MEDIA_PLAY_PAUSE: tap_vk(VK_MEDIA_PLAY_PAUSE); break;
        case LATCH_ACTION_MEDIA_NEXT:       tap_vk(VK_MEDIA_NEXT_TRACK); break;
        case LATCH_ACTION_MEDIA_PREV:       tap_vk(VK_MEDIA_PREV_TRACK); break;
        case LATCH_ACTION_MEDIA_STOP:       tap_vk(VK_MEDIA_STOP);       break;
        case LATCH_ACTION_VOLUME_UP:        tap_vk(VK_VOLUME_UP);        break;
        case LATCH_ACTION_VOLUME_DOWN:      tap_vk(VK_VOLUME_DOWN);      break;
        case LATCH_ACTION_VOLUME_MUTE:      tap_vk(VK_VOLUME_MUTE);      break;
        case LATCH_ACTION_BRIGHTNESS_UP:    adjust_brightness(+10);      break;
        case LATCH_ACTION_BRIGHTNESS_DOWN:  adjust_brightness(-10);      break;
        case LATCH_ACTION_TASK_VIEW:        tap_combo(VK_LWIN, VK_TAB);  break;
        case LATCH_ACTION_SHOW_DESKTOP:     tap_combo(VK_LWIN, 'D');     break;
        case LATCH_ACTION_DESKTOP_LEFT:     tap_combo3(VK_LWIN, VK_LCONTROL, VK_LEFT);  break;
        case LATCH_ACTION_DESKTOP_RIGHT:    tap_combo3(VK_LWIN, VK_LCONTROL, VK_RIGHT); break;
        case LATCH_ACTION_COPY:             tap_combo(VK_LCONTROL, 'C'); break;
        case LATCH_ACTION_PASTE:            tap_combo(VK_LCONTROL, 'V'); break;
        case LATCH_ACTION_CUT:              tap_combo(VK_LCONTROL, 'X'); break;
        default: break;
    }
}


/* --- custom keyboard shortcut firing --- */

#include <ctype.h>

static WORD vk_from_name(const char *name)
{
    if (!name || !*name) return 0;
    if (!_stricmp(name, "ctrl"))      return VK_LCONTROL;
    if (!_stricmp(name, "alt"))       return VK_LMENU;
    if (!_stricmp(name, "shift"))     return VK_LSHIFT;
    if (!_stricmp(name, "win"))       return VK_LWIN;
    if (!_stricmp(name, "space"))     return VK_SPACE;
    if (!_stricmp(name, "tab"))       return VK_TAB;
    if (!_stricmp(name, "enter"))     return VK_RETURN;
    if (!_stricmp(name, "esc"))       return VK_ESCAPE;
    if (!_stricmp(name, "backspace")) return VK_BACK;
    if (!_stricmp(name, "delete"))    return VK_DELETE;
    if (!_stricmp(name, "up"))        return VK_UP;
    if (!_stricmp(name, "down"))      return VK_DOWN;
    if (!_stricmp(name, "left"))      return VK_LEFT;
    if (!_stricmp(name, "right"))     return VK_RIGHT;
    if (!_stricmp(name, "home"))      return VK_HOME;
    if (!_stricmp(name, "end"))       return VK_END;
    if (!_stricmp(name, "pgup"))      return VK_PRIOR;
    if (!_stricmp(name, "pgdn"))      return VK_NEXT;

    /* F1 .. F24 */
    if ((name[0] == 'f' || name[0] == 'F') && name[1]) {
        int n = atoi(name + 1);
        if (n >= 1 && n <= 24) return (WORD)(VK_F1 + (n - 1));
    }

    /* Single character: letter or digit. */
    if (strlen(name) == 1) {
        char c = (char)toupper((unsigned char)name[0]);
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) return (WORD)c;
    }
    return 0;
}

void latch_action_fire_shortcut(const char *spec)
{
    if (!spec || !*spec) return;

    /* Parse "ctrl+shift+s" into tokens. */
    char buf[128];
    strncpy_s(buf, sizeof(buf), spec, _TRUNCATE);

    char  *parts[8] = { 0 };
    int    n_parts = 0;
    char  *ctx = NULL;
    char  *tok = strtok_s(buf, "+", &ctx);
    while (tok && n_parts < 8) {
        parts[n_parts++] = tok;
        tok = strtok_s(NULL, "+", &ctx);
    }
    if (n_parts == 0) return;

    WORD vks[8];
    for (int i = 0; i < n_parts; ++i) {
        vks[i] = vk_from_name(parts[i]);
        if (vks[i] == 0) return;   /* unknown key -> abort */
    }

    /* Last token is the "main" key, everything before is modifiers.
       Build mod-down ... main-down ... main-up ... mod-up (reversed). */
    int main_idx = n_parts - 1;
    INPUT events[16];
    int   k = 0;
    for (int i = 0; i < main_idx; ++i)       mk(&events[k++], vks[i], 0);
    mk(&events[k++], vks[main_idx], 0);
    mk(&events[k++], vks[main_idx], KEYEVENTF_KEYUP);
    for (int i = main_idx - 1; i >= 0; --i)  mk(&events[k++], vks[i], KEYEVENTF_KEYUP);

    send_clean(events, k);
}
