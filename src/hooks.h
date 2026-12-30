/*
 * Latch hooks module - low-level keyboard + mouse hooks.
 *
 * Owns the "is the latch key currently held?" state and suppresses
 * mouse cursor movement while it is. Also exposes a "force-freeze"
 * override used by the calibration flow (freeze cursor without the
 * key being held).
 */

#pragma once

#include <windows.h>

typedef enum {
    LATCH_STATE_IDLE = 0,
    LATCH_STATE_HELD = 1,
} LatchState;

typedef void (*LatchStateCallback)(LatchState new_state, void *user);

int  latch_hooks_init(UINT vk, LatchStateCallback cb, void *user);
void latch_hooks_shutdown(void);
int  latch_hooks_is_held(void);

/* Force cursor freeze regardless of whether the latch key is held.
   Used by the calibration flow. 1 = freeze, 0 = normal. */
void latch_hooks_set_force_freeze(int freeze);
