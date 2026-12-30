/*
 * Latch calibration engine - implementation.
 */

#include "calib.h"

#include <stdio.h>
#include <stdlib.h>

static LatchCalibStep g_step = LATCH_CALIB_IDLE;
static int            g_tl_x, g_tl_y;
static int            g_tr_x, g_tr_y;
static int            g_bl_x, g_bl_y;
static int            g_br_x, g_br_y;

void latch_calib_start(void)
{
    g_step = LATCH_CALIB_WAIT_TL;
}

void latch_calib_cancel(void)
{
    g_step = LATCH_CALIB_IDLE;
}

LatchCalibStep latch_calib_step(void)
{
    return g_step;
}

const char *latch_calib_prompt(void)
{
    switch (g_step) {
        case LATCH_CALIB_WAIT_TL:
            return "Touch the TOP-LEFT corner of your trackpad, then lift.";
        case LATCH_CALIB_LIFT_TL:
            return "  ... recorded top-left. Lift your finger.";
        case LATCH_CALIB_WAIT_TR:
            return "Touch the TOP-RIGHT corner of your trackpad, then lift.";
        case LATCH_CALIB_LIFT_TR:
            return "  ... recorded top-right. Lift your finger.";
        case LATCH_CALIB_WAIT_BL:
            return "Touch the BOTTOM-LEFT corner of your trackpad, then lift.";
        case LATCH_CALIB_LIFT_BL:
            return "  ... recorded bottom-left. Lift your finger.";
        case LATCH_CALIB_WAIT_BR:
            return "Touch the BOTTOM-RIGHT corner of your trackpad, then lift.";
        case LATCH_CALIB_LIFT_BR:
            return "  ... recorded bottom-right. Lift your finger.";
        default:
            return NULL;
    }
}

/* Find the single tip-down contact, if any. Returns NULL if 0 or >1
   touches, because calibration wants a clean single-finger press. */
static const LatchContact *single_tip(const LatchContact *cs, int n)
{
    const LatchContact *touch = NULL;
    int count = 0;
    for (int i = 0; i < n; ++i) {
        if (cs[i].tip_down) {
            touch = &cs[i];
            ++count;
        }
    }
    return (count == 1) ? touch : NULL;
}

/* Everyone lifted? */
static int all_lifted(const LatchContact *cs, int n)
{
    for (int i = 0; i < n; ++i) {
        if (cs[i].tip_down) return 0;
    }
    return 1;
}

int latch_calib_feed(const LatchContact *contacts, int n)
{
    const LatchContact *t;

    switch (g_step) {
        case LATCH_CALIB_WAIT_TL:
            t = single_tip(contacts, n);
            if (t) {
                g_tl_x = t->x; g_tl_y = t->y;
                g_step = LATCH_CALIB_LIFT_TL;
                return 1;
            }
            break;
        case LATCH_CALIB_LIFT_TL:
            if (all_lifted(contacts, n)) {
                g_step = LATCH_CALIB_WAIT_TR;
                return 1;
            }
            break;
        case LATCH_CALIB_WAIT_TR:
            t = single_tip(contacts, n);
            if (t) {
                g_tr_x = t->x; g_tr_y = t->y;
                g_step = LATCH_CALIB_LIFT_TR;
                return 1;
            }
            break;
        case LATCH_CALIB_LIFT_TR:
            if (all_lifted(contacts, n)) {
                g_step = LATCH_CALIB_WAIT_BL;
                return 1;
            }
            break;
        case LATCH_CALIB_WAIT_BL:
            t = single_tip(contacts, n);
            if (t) {
                g_bl_x = t->x; g_bl_y = t->y;
                g_step = LATCH_CALIB_LIFT_BL;
                return 1;
            }
            break;
        case LATCH_CALIB_LIFT_BL:
            if (all_lifted(contacts, n)) {
                g_step = LATCH_CALIB_WAIT_BR;
                return 1;
            }
            break;
        case LATCH_CALIB_WAIT_BR:
            t = single_tip(contacts, n);
            if (t) {
                g_br_x = t->x; g_br_y = t->y;
                g_step = LATCH_CALIB_LIFT_BR;
                return 1;
            }
            break;
        case LATCH_CALIB_LIFT_BR:
            if (all_lifted(contacts, n)) {
                g_step = LATCH_CALIB_DONE;
                return 1;
            }
            break;
        default:
            break;
    }
    return 0;
}

static int mn(int a, int b, int c, int d) {
    int m = a; if (b < m) m = b; if (c < m) m = c; if (d < m) m = d; return m;
}
static int mx(int a, int b, int c, int d) {
    int m = a; if (b > m) m = b; if (c > m) m = c; if (d > m) m = d; return m;
}

LatchBounds latch_calib_result(void)
{
    LatchBounds b;
    b.min_x = mn(g_tl_x, g_tr_x, g_bl_x, g_br_x);
    b.max_x = mx(g_tl_x, g_tr_x, g_bl_x, g_br_x);
    b.min_y = mn(g_tl_y, g_tr_y, g_bl_y, g_br_y);
    b.max_y = mx(g_tl_y, g_tr_y, g_bl_y, g_br_y);
    b.known = 1;
    return b;
}

int latch_calib_load_file(const char *path, LatchBounds *out)
{
    FILE *f = fopen(path, "r");
    if (!f) return 0;

    int mnx = 0, mxx = 0, mny = 0, mxy = 0;
    int got = fscanf(f, "min_x=%d\nmax_x=%d\nmin_y=%d\nmax_y=%d\n",
                     &mnx, &mxx, &mny, &mxy);
    fclose(f);
    if (got != 4) return 0;

    out->min_x = mnx; out->max_x = mxx;
    out->min_y = mny; out->max_y = mxy;
    out->known = 1;
    return 1;
}

int latch_calib_save_file(const char *path, LatchBounds b)
{
    FILE *f = fopen(path, "w");
    if (!f) return 0;
    fprintf(f, "min_x=%d\nmax_x=%d\nmin_y=%d\nmax_y=%d\n",
            b.min_x, b.max_x, b.min_y, b.max_y);
    fclose(f);
    return 1;
}
