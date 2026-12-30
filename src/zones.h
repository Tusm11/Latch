/*
 * Latch zones module - classify a touch position into a region.
 *
 * Two classification schemes, pick one per use:
 *
 *   EDGES+BUTTONS (original):
 *     left-edge slider, right-edge slider, top-row buttons, center.
 *     Good on big trackpads. Fails on small ones where edges aren't
 *     physically reachable.
 *
 *   3x3 GRID (small-trackpad friendly):
 *     Top-Left,    Top,    Top-Right
 *     Left,        Center, Right
 *     Bottom-Left, Bottom, Bottom-Right
 *     Nine named cells. Works regardless of pad size because it just
 *     splits the observed area into thirds.
 */

#pragma once

/* --- Edges + buttons scheme --- */

typedef enum {
    LATCH_ZONE_NONE = 0,
    LATCH_ZONE_LEFT,
    LATCH_ZONE_RIGHT,
    LATCH_ZONE_BUTTON,
    LATCH_ZONE_CENTER,
} LatchZoneKind;

typedef struct {
    LatchZoneKind kind;
    int           index;     /* button index if kind == BUTTON */
    float         slider_t;  /* 0..1 position if LEFT/RIGHT */
    float         nx, ny;    /* normalized 0..1 touch position */
} LatchZone;

typedef struct {
    float edge_frac;         /* left/right strip width, default 0.08 */
    float top_frac;          /* top strip height, default 0.15 */
    int   button_count;      /* 1..8 */
} LatchLayout;

LatchLayout latch_layout_default(void);

LatchZone   latch_zone_classify(int x, int y,
                                int min_x, int max_x,
                                int min_y, int max_y,
                                const LatchLayout *layout);

/* --- 3x3 grid scheme --- */

typedef enum {
    LATCH_GRID_NONE = -1,
    LATCH_GRID_TL = 0, LATCH_GRID_T = 1, LATCH_GRID_TR = 2,
    LATCH_GRID_L  = 3, LATCH_GRID_C = 4, LATCH_GRID_R  = 5,
    LATCH_GRID_BL = 6, LATCH_GRID_B = 7, LATCH_GRID_BR = 8,
} LatchGridCell;

const char   *latch_grid_name(LatchGridCell c);

/* Legacy equal-thirds classifier (kept for reference and fallback). */
LatchGridCell latch_grid_classify(int x, int y,
                                  int min_x, int max_x,
                                  int min_y, int max_y);

/* Physical-mm classifier. Corner cells are `corner_mm` wide/tall on
   every laptop, capped at 35%% of each dimension to keep a usable
   center. If mm_per_unit_x/y are 0, falls back to equal thirds. */
LatchGridCell latch_grid_classify_mm(int x, int y,
                                     int min_x, int max_x,
                                     int min_y, int max_y,
                                     float mm_per_unit_x,
                                     float mm_per_unit_y,
                                     float corner_mm);
