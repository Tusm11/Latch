/*
 * Latch layout - the 9 grid cells' action assignments.
 *
 * File format (latch_layout.cfg, next to latch.exe):
 *
 *   # Edit and restart Latch to apply.
 *   # Available actions: none, media_play_pause, media_next, media_prev,
 *   # media_stop, volume_up, volume_down, volume_mute,
 *   # brightness_up, brightness_down, task_view, show_desktop,
 *   # desktop_left, desktop_right, copy, paste, cut.
 *
 *   TL=media_prev
 *   T =media_play_pause
 *   TR=media_next
 *   L =volume_down
 *   C =volume_mute
 *   R =volume_up
 *   BL=brightness_down
 *   B =task_view
 *   BR=brightness_up
 */

#pragma once

#include "actions.h"

typedef struct {
    LatchActionId cells[9];        /* indexed by LatchGridCell (TL=0 .. BR=8) */
    char custom_keys[9][64];       /* if cells[i] == LATCH_ACTION_CUSTOM_SHORTCUT,
                                      this holds "ctrl+shift+s" style spec. */
} LatchLayoutConfig;

LatchLayoutConfig latch_layout_defaults(void);

int latch_layout_load_file(const char *path, LatchLayoutConfig *out);
int latch_layout_save_file(const char *path, const LatchLayoutConfig *in);
