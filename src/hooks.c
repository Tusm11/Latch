/*
 * Latch hooks module - implementation.
 */

#include "hooks.h"

/* Must match actions.c LATCH_INJECT_MAGIC. SendInput events we generate
   ourselves carry this value in dwExtraInfo so the hook can skip them
   -- otherwise re-pressing the latch key after a combo would look like
   a fresh user press. */
#define LATCH_INJECT_MAGIC 0x4C415443

static HHOOK              g_kbd   = NULL;
static HHOOK              g_mouse = NULL;
static UINT               g_vk    = 0;
static volatile LONG      g_held  = 0;
static volatile LONG      g_force_freeze = 0;
static LatchStateCallback g_cb    = NULL;
static void              *g_user  = NULL;

static LRESULT CALLBACK kbd_proc(int nCode, WPARAM wParam, LPARAM lParam)
{
    if (nCode == HC_ACTION) {
        KBDLLHOOKSTRUCT *k = (KBDLLHOOKSTRUCT *)lParam;
        /* Skip events we injected ourselves (combo-send scaffolding).
           They pass through to Windows unchanged but don't change our
           latch state. */
        if (k->dwExtraInfo == LATCH_INJECT_MAGIC) {
            return CallNextHookEx(g_kbd, nCode, wParam, lParam);
        }
        if (k->vkCode == g_vk) {
            if (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN) {
                if (InterlockedExchange(&g_held, 1) == 0 && g_cb) {
                    g_cb(LATCH_STATE_HELD, g_user);
                }
            } else if (wParam == WM_KEYUP || wParam == WM_SYSKEYUP) {
                if (InterlockedExchange(&g_held, 0) == 1 && g_cb) {
                    g_cb(LATCH_STATE_IDLE, g_user);
                }
            }
        }
    }
    return CallNextHookEx(g_kbd, nCode, wParam, lParam);
}

static LRESULT CALLBACK mouse_proc(int nCode, WPARAM wParam, LPARAM lParam)
{
    /* While latched (or forced), the trackpad belongs to Latch alone.
       Swallow every mouse event -- movement, clicks, scroll, X-buttons.
       Normal trackpad behavior resumes the moment the latch key is
       released. */
    if (nCode == HC_ACTION && (g_held || g_force_freeze)) {
        return 1;
    }
    return CallNextHookEx(g_mouse, nCode, wParam, lParam);
}

int latch_hooks_init(UINT vk, LatchStateCallback cb, void *user)
{
    g_vk   = vk;
    g_cb   = cb;
    g_user = user;

    HINSTANCE hInst = GetModuleHandleW(NULL);
    g_kbd = SetWindowsHookExW(WH_KEYBOARD_LL, kbd_proc, hInst, 0);
    if (!g_kbd) return (int)GetLastError();
    g_mouse = SetWindowsHookExW(WH_MOUSE_LL, mouse_proc, hInst, 0);
    if (!g_mouse) {
        int err = (int)GetLastError();
        UnhookWindowsHookEx(g_kbd);
        g_kbd = NULL;
        return err;
    }
    return 0;
}

void latch_hooks_shutdown(void)
{
    if (g_mouse) { UnhookWindowsHookEx(g_mouse); g_mouse = NULL; }
    if (g_kbd)   { UnhookWindowsHookEx(g_kbd);   g_kbd   = NULL; }
    g_held = 0;
    g_force_freeze = 0;
    g_cb = NULL;
    g_user = NULL;
}

int  latch_hooks_is_held(void) {
    return InterlockedCompareExchange(&g_held, 0, 0) != 0;
}

void latch_hooks_set_force_freeze(int freeze) {
    InterlockedExchange(&g_force_freeze, freeze ? 1 : 0);
}
