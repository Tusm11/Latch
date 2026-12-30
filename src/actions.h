/*
 * Latch actions module - fires Win32 actions in response to taps.
 *
 * Volume and media are the easy wins: SendInput with VK_VOLUME_* /
 * VK_MEDIA_* is one call each and Windows' own overlay appears.
 * Brightness uses PowerShell for now; swap to WMI COM later.
 */

#pragma once

typedef enum {
    LATCH_ACTION_NONE = 0,

    LATCH_ACTION_MEDIA_PLAY_PAUSE,
    LATCH_ACTION_MEDIA_NEXT,
    LATCH_ACTION_MEDIA_PREV,
    LATCH_ACTION_MEDIA_STOP,

    LATCH_ACTION_VOLUME_UP,
    LATCH_ACTION_VOLUME_DOWN,
    LATCH_ACTION_VOLUME_MUTE,

    LATCH_ACTION_BRIGHTNESS_UP,
    LATCH_ACTION_BRIGHTNESS_DOWN,

    LATCH_ACTION_TASK_VIEW,
    LATCH_ACTION_SHOW_DESKTOP,
    LATCH_ACTION_DESKTOP_LEFT,
    LATCH_ACTION_DESKTOP_RIGHT,

    LATCH_ACTION_COPY,
    LATCH_ACTION_PASTE,
    LATCH_ACTION_CUT,

    LATCH_ACTION_CUSTOM_SHORTCUT,   /* fires a user-defined key combo */
    LATCH_ACTION__COUNT
} LatchActionId;

/* Short human-readable name for printing. */
const char *latch_action_name(LatchActionId a);

/* Config-file identifier (e.g. "volume_up", "media_play_pause").
   Always lowercase, underscores, stable across versions. */
const char *latch_action_key(LatchActionId a);

/* Inverse of latch_action_key(). Returns LATCH_ACTION_NONE on no match. */
LatchActionId latch_action_from_key(const char *key);

/* Execute the action now. */
void latch_action_fire(LatchActionId a);
