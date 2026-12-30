/*
 * Latch calibration engine.
 *
 * Guides the user through touching the four corners of their trackpad
 * to learn its actual reachable area. Persists the result to a file.
 *
 * Flow:
 *   WAIT_TL    -- prompt "touch top-left";    wait for tip-down
 *   LIFT_TL    -- recorded TL;               wait for tip-up
 *   WAIT_TR    -- prompt "touch top-right";   wait for tip-down
 *   LIFT_TR    -- ...
 *   WAIT_BL, LIFT_BL, WAIT_BR, LIFT_BR, DONE
 *
 * Caller drives the flow by calling latch_calib_feed() on every touch
 * it sees. The module tells the caller when the prompt changes and when
 * calibration is complete.
 */

#pragma once

#include "input.h"

typedef enum {
    LATCH_CALIB_IDLE = 0,
    LATCH_CALIB_WAIT_TL, LATCH_CALIB_LIFT_TL,
    LATCH_CALIB_WAIT_TR, LATCH_CALIB_LIFT_TR,
    LATCH_CALIB_WAIT_BL, LATCH_CALIB_LIFT_BL,
    LATCH_CALIB_WAIT_BR, LATCH_CALIB_LIFT_BR,
    LATCH_CALIB_DONE,
} LatchCalibStep;

/* Begin a fresh calibration. Advances to WAIT_TL. */
void latch_calib_start(void);

/* Abandon in-progress calibration (goes back to IDLE). */
void latch_calib_cancel(void);

LatchCalibStep latch_calib_step(void);

/* Human-readable prompt for the current step, or NULL at IDLE/DONE. */
const char *latch_calib_prompt(void);

/* Feed one touch report. Returns 1 if the step advanced because of
   this touch (so the caller can print the new prompt), else 0. */
int latch_calib_feed(const LatchContact *contacts, int n);

/* Only meaningful after step reaches DONE. */
LatchBounds latch_calib_result(void);

/* Load/save bounds from/to a plain-text file.
   Return 1 on success, 0 on failure. */
int latch_calib_load_file(const char *path, LatchBounds *out);
int latch_calib_save_file(const char *path, LatchBounds b);
