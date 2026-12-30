/*
 * Latch zones module - implementation.
 */

#include "zones.h"

LatchLayout latch_layout_default(void)
{
    LatchLayout l;
    l.edge_frac    = 0.08f;
    l.top_frac     = 0.15f;
    l.button_count = 4;
    return l;
}

/* Helper: normalize raw to 0..1 inside [min, max]. */
static float norm(int v, int lo, int hi)
{
    int range = hi - lo;
    if (range <= 0) return 0.0f;
    float n = (float)(v - lo) / (float)range;
    if (n < 0.0f) return 0.0f;
    if (n > 1.0f) return 1.0f;
    return n;
}

LatchZone latch_zone_classify(int x, int y,
                              int min_x, int max_x,
                              int min_y, int max_y,
                              const LatchLayout *layout)
{
    LatchZone z = { LATCH_ZONE_NONE, 0, 0.0f, 0.0f, 0.0f };
    if (max_x - min_x <= 0 || max_y - min_y <= 0) return z;

    z.nx = norm(x, min_x, max_x);
    z.ny = norm(y, min_y, max_y);

    if (z.nx < layout->edge_frac) {
        z.kind     = LATCH_ZONE_LEFT;
        z.slider_t = z.ny;
        return z;
    }
    if (z.nx > (1.0f - layout->edge_frac)) {
        z.kind     = LATCH_ZONE_RIGHT;
        z.slider_t = z.ny;
        return z;
    }
    if (z.ny < layout->top_frac) {
        float lo = layout->edge_frac;
        float hi = 1.0f - layout->edge_frac;
        if (hi > lo && layout->button_count > 0) {
            float rel = (z.nx - lo) / (hi - lo);
            int   idx = (int)(rel * (float)layout->button_count);
            if (idx < 0) idx = 0;
            if (idx >= layout->button_count) idx = layout->button_count - 1;
            z.kind  = LATCH_ZONE_BUTTON;
            z.index = idx;
            return z;
        }
    }
    z.kind = LATCH_ZONE_CENTER;
    return z;
}

/* --- 3x3 grid --- */

const char *latch_grid_name(LatchGridCell c)
{
    switch (c) {
        case LATCH_GRID_TL: return "TL";
        case LATCH_GRID_T:  return "T ";
        case LATCH_GRID_TR: return "TR";
        case LATCH_GRID_L:  return "L ";
        case LATCH_GRID_C:  return "C ";
        case LATCH_GRID_R:  return "R ";
        case LATCH_GRID_BL: return "BL";
        case LATCH_GRID_B:  return "B ";
        case LATCH_GRID_BR: return "BR";
        default:            return "--";
    }
}

LatchGridCell latch_grid_classify(int x, int y,
                                  int min_x, int max_x,
                                  int min_y, int max_y)
{
    if (max_x - min_x <= 0 || max_y - min_y <= 0) return LATCH_GRID_NONE;

    float nx = norm(x, min_x, max_x);
    float ny = norm(y, min_y, max_y);

    int col = (nx < 1.0f / 3.0f) ? 0 : (nx < 2.0f / 3.0f ? 1 : 2);
    int row = (ny < 1.0f / 3.0f) ? 0 : (ny < 2.0f / 3.0f ? 1 : 2);
    return (LatchGridCell)(row * 3 + col);
}
