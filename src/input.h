/*
 * Latch input module - reads per-finger touch data from a Precision
 * Touchpad via Raw Input + HID API.
 *
 * Two kinds of bounds are exposed:
 *   - logical bounds: what the HID descriptor says the pad can report.
 *     These are often larger than what the user can actually reach.
 *   - observed bounds: the min/max of actual touch positions seen so
 *     far. Grows as the user explores the pad. Use these for zone math.
 */

#pragma once

#include <windows.h>

#define LATCH_MAX_CONTACTS 10

typedef struct {
    int contact_id;   /* stable per-finger id across reports */
    int x;            /* raw device x */
    int y;            /* raw device y */
    int tip_down;     /* 1 = pressed, 0 = hover/none */
    int collection;   /* HID link collection index - debug */
} LatchContact;

typedef struct {
    int min_x, max_x;
    int min_y, max_y;
    int known;        /* 0 until a device has been seen */
} LatchBounds;

/* Physical dimensions learned from the HID descriptor: how many
   millimeters each logical unit represents. Zero means "unknown"
   (descriptor missing or malformed); callers should fall back to a
   sane default (~0.08 mm/unit, typical for Precision Touchpads). */
typedef struct {
    float mm_per_unit_x;
    float mm_per_unit_y;
    int   known;
} LatchPhysical;

typedef void (*LatchInputCallback)(const LatchContact *contacts,
                                   int count,
                                   int reported_contact_count,
                                   void *user);

int  latch_input_init(HWND hwnd, LatchInputCallback cb, void *user);
void latch_input_handle_wm_input(HRAWINPUT hri);
void latch_input_shutdown(void);

/* What the HID descriptor says. Rarely reflects reachable area. */
LatchBounds latch_input_logical_bounds(void);

/* Learned from actual touches. Expands as the user explores the pad.
   This is the one to use for zone math. Starts unknown; becomes known
   after the first touch; keeps expanding thereafter. */
LatchBounds latch_input_observed_bounds(void);

/* Reset observed bounds (e.g. "re-calibrate"). */
void latch_input_reset_observed(void);

/* Physical scale of the device (mm per logical unit). */
LatchPhysical latch_input_physical(void);
