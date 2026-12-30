/*
 * Latch - Spike B: Modifier key + cursor freeze
 *
 * Goal: prove we can detect a held modifier key and freeze the mouse
 * cursor cleanly while it's held, then release it on key-up.
 *
 * Run: build.bat, then spike_b.exe. Hold Right Ctrl -> cursor freezes.
 * Release -> cursor moves again. Press Esc in the console (not held)
 * to exit.
 *
 * What this does:
 *   1. Installs a low-level keyboard hook (WH_KEYBOARD_LL) watching for
 *      Right Ctrl down / up.
 *   2. Installs a low-level mouse hook (WH_MOUSE_LL) that swallows
 *      WM_MOUSEMOVE while latched.
 *   3. Logs latch state transitions and mouse-move suppressions.
 *
 * What this does NOT do: no trackpad reading, no HUD, no actions.
 * Just the control surface.
 *
 * Why Right Ctrl: Right Alt is AltGr on many layouts (breaks typing),
 * Caps Lock is destructive if misfired, Right Ctrl is almost never
 * used as a modifier and sits conveniently under the right thumb.
 */

#include <windows.h>
#include <stdio.h>

static HHOOK g_kbd_hook   = NULL;
static HHOOK g_mouse_hook = NULL;
static volatile LONG g_latched = 0; /* 0 = not held, 1 = held */
static volatile LONG g_suppressed_moves = 0;

/* Change this to try a different latch key. */
#define LATCH_VK VK_RCONTROL

static LRESULT CALLBACK kbd_proc(int nCode, WPARAM wParam, LPARAM lParam)
{
    if (nCode != HC_ACTION) {
        return CallNextHookEx(g_kbd_hook, nCode, wParam, lParam);
    }

    KBDLLHOOKSTRUCT *k = (KBDLLHOOKSTRUCT *)lParam;
    if (k->vkCode == LATCH_VK) {
        if (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN) {
            if (InterlockedExchange(&g_latched, 1) == 0) {
                printf("[latch ON]\n");
                fflush(stdout);
            }
        } else if (wParam == WM_KEYUP || wParam == WM_SYSKEYUP) {
            if (InterlockedExchange(&g_latched, 0) == 1) {
                LONG moves = InterlockedExchange(&g_suppressed_moves, 0);
                printf("[latch OFF]  suppressed %ld mouse moves\n", moves);
                fflush(stdout);
            }
        }
    }
    return CallNextHookEx(g_kbd_hook, nCode, wParam, lParam);
}

static LRESULT CALLBACK mouse_proc(int nCode, WPARAM wParam, LPARAM lParam)
{
    if (nCode == HC_ACTION && g_latched && wParam == WM_MOUSEMOVE) {
        InterlockedIncrement(&g_suppressed_moves);
        return 1; /* swallow - cursor does not move */
    }
    return CallNextHookEx(g_mouse_hook, nCode, wParam, lParam);
}

int main(void)
{
    HINSTANCE hInst = GetModuleHandleW(NULL);

    g_kbd_hook = SetWindowsHookExW(WH_KEYBOARD_LL, kbd_proc, hInst, 0);
    if (!g_kbd_hook) {
        fprintf(stderr, "SetWindowsHookExW(WH_KEYBOARD_LL) failed: %lu\n",
                GetLastError());
        return 1;
    }

    g_mouse_hook = SetWindowsHookExW(WH_MOUSE_LL, mouse_proc, hInst, 0);
    if (!g_mouse_hook) {
        fprintf(stderr, "SetWindowsHookExW(WH_MOUSE_LL) failed: %lu\n",
                GetLastError());
        UnhookWindowsHookEx(g_kbd_hook);
        return 1;
    }

    printf("Latch Spike B -- Modifier + cursor freeze\n");
    printf("Hold RIGHT CTRL: cursor should freeze.\n");
    printf("Release:         cursor should move again.\n");
    printf("Close window / Ctrl+C in console to exit.\n\n");
    fflush(stdout);

    /* Low-level hooks require a message loop on the installing thread. */
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    UnhookWindowsHookEx(g_mouse_hook);
    UnhookWindowsHookEx(g_kbd_hook);
    return 0;
}
