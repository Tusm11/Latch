/*
 * Latch actions module - implementation.
 */

#include "actions.h"

#include <windows.h>
#include <string.h>

/* --- key sending helpers --- */

static void tap_vk(WORD vk)
{
    INPUT in[2] = { 0 };
    in[0].type       = INPUT_KEYBOARD;
    in[0].ki.wVk     = vk;
    in[1].type       = INPUT_KEYBOARD;
    in[1].ki.wVk     = vk;
    in[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, in, sizeof(INPUT));
}

static void tap_combo(WORD mod, WORD vk)
{
    INPUT in[4] = { 0 };
    in[0].type = INPUT_KEYBOARD;  in[0].ki.wVk = mod;
    in[1].type = INPUT_KEYBOARD;  in[1].ki.wVk = vk;
    in[2].type = INPUT_KEYBOARD;  in[2].ki.wVk = vk;   in[2].ki.dwFlags = KEYEVENTF_KEYUP;
    in[3].type = INPUT_KEYBOARD;  in[3].ki.wVk = mod;  in[3].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(4, in, sizeof(INPUT));
}

static void tap_combo3(WORD m1, WORD m2, WORD vk)
{
    INPUT in[6] = { 0 };
    in[0].type = INPUT_KEYBOARD;  in[0].ki.wVk = m1;
    in[1].type = INPUT_KEYBOARD;  in[1].ki.wVk = m2;
    in[2].type = INPUT_KEYBOARD;  in[2].ki.wVk = vk;
    in[3].type = INPUT_KEYBOARD;  in[3].ki.wVk = vk;   in[3].ki.dwFlags = KEYEVENTF_KEYUP;
    in[4].type = INPUT_KEYBOARD;  in[4].ki.wVk = m2;   in[4].ki.dwFlags = KEYEVENTF_KEYUP;
    in[5].type = INPUT_KEYBOARD;  in[5].ki.wVk = m1;   in[5].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(6, in, sizeof(INPUT));
}

static void adjust_brightness(int delta)
{
    wchar_t cmd[512];
    wsprintfW(cmd,
        L"$b=(Get-CimInstance -Namespace root/WMI -ClassName WmiMonitorBrightness).CurrentBrightness;"
        L"$n=[Math]::Max(0,[Math]::Min(100,$b+(%d)));"
        L"(Get-CimInstance -Namespace root/WMI -ClassName WmiMonitorBrightnessMethods).WmiSetBrightness(1,$n)",
        delta);
    SHELLEXECUTEINFOW sei = { sizeof(sei) };
    sei.fMask        = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb       = L"open";
    sei.lpFile       = L"powershell.exe";
    sei.lpParameters = cmd;
    sei.nShow        = SW_HIDE;
    if (ShellExecuteExW(&sei) && sei.hProcess) {
        CloseHandle(sei.hProcess);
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
