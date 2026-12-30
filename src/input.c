/*
 * Latch input module - implementation.
 */

#include "input.h"

#include <hidsdi.h>
#include <stdio.h>
#include <math.h>
#include <stdlib.h>

#define TOUCHPAD_USAGE_PAGE  0x0D
#define TOUCHPAD_USAGE       0x05
#define GENERIC_DESKTOP_PAGE 0x01
#define DIGITIZER_PAGE       0x0D
#define USAGE_X              0x30
#define USAGE_Y              0x31
#define USAGE_TIP_SWITCH     0x42
#define USAGE_CONTACT_ID     0x51
#define USAGE_CONTACT_COUNT  0x54

#define MAX_DEVICES 8

static float mm_per_logical_unit(const HIDP_VALUE_CAPS *cap);

typedef struct {
    HANDLE                hDevice;
    PHIDP_PREPARSED_DATA  ppd;
    HIDP_CAPS             caps;
} DeviceInfo;

static DeviceInfo         g_devices[MAX_DEVICES];
static int                g_device_count = 0;
static LatchInputCallback g_cb           = NULL;
static void              *g_user         = NULL;
static LatchBounds        g_logical      = { 0, 0, 0, 0, 0 };
static LatchBounds        g_observed     = { 0, 0, 0, 0, 0 };
static LatchPhysical      g_physical     = { 0.0f, 0.0f, 0 };

static void learn_logical_bounds(DeviceInfo *d)
{
    if (g_logical.known) return;

    USHORT n = d->caps.NumberInputValueCaps;
    if (n == 0) return;

    PHIDP_VALUE_CAPS caps = (PHIDP_VALUE_CAPS)malloc(sizeof(HIDP_VALUE_CAPS) * n);
    if (!caps) return;
    if (HidP_GetValueCaps(HidP_Input, caps, &n, d->ppd) != HIDP_STATUS_SUCCESS) {
        free(caps);
        return;
    }

    int have_x = 0, have_y = 0;
    for (USHORT i = 0; i < n && !(have_x && have_y); ++i) {
        if (caps[i].UsagePage != GENERIC_DESKTOP_PAGE) continue;
        USAGE u = caps[i].IsRange ? caps[i].Range.UsageMin
                                  : caps[i].NotRange.Usage;
        if (u == USAGE_X && !have_x) {
            g_logical.min_x = (int)caps[i].LogicalMin;
            g_logical.max_x = (int)caps[i].LogicalMax;
            float mm = mm_per_logical_unit(&caps[i]);
            if (mm > 0.0f) g_physical.mm_per_unit_x = mm;
            have_x = 1;
        } else if (u == USAGE_Y && !have_y) {
            g_logical.min_y = (int)caps[i].LogicalMin;
            g_logical.max_y = (int)caps[i].LogicalMax;
            float mm = mm_per_logical_unit(&caps[i]);
            if (mm > 0.0f) g_physical.mm_per_unit_y = mm;
            have_y = 1;
        }
    }
    free(caps);
    if (have_x && have_y) {
        g_logical.known = 1;
    }
    if (g_physical.mm_per_unit_x > 0.0f && g_physical.mm_per_unit_y > 0.0f) {
        g_physical.known = 1;
    }
    fprintf(stdout,
            "[hid] bounds x:%d..%d y:%d..%d  physical: %.4f mm/unit X, "
            "%.4f mm/unit Y (%s)\n",
            g_logical.min_x, g_logical.max_x,
            g_logical.min_y, g_logical.max_y,
            g_physical.mm_per_unit_x, g_physical.mm_per_unit_y,
            g_physical.known ? "from descriptor" : "unknown, will fall back");
    fflush(stdout);
}

/* Decode HID Units / UnitsExp / Physical Min-Max into
   millimeters-per-logical-unit. Returns 0.0 if the descriptor does
   not expose usable physical info (we fall back to a sane default
   in the caller). See HID 1.11 section 6.2.2.7. */
static float mm_per_logical_unit(const HIDP_VALUE_CAPS *cap)
{
    if (cap->LogicalMax <= cap->LogicalMin) return 0.0f;
    if (cap->PhysicalMax <= cap->PhysicalMin) return 0.0f;

    /* Units byte 0 bits 0-3 = measurement system; bits 4-7 = length unit.
       We want System=1 (SI linear) and Length=1 (cm). Anything else
       we treat as unknown and fall back. */
    ULONG units = cap->Units;
    if ((units & 0x0F) != 0x01) return 0.0f;             /* not SI */
    if (((units >> 4) & 0x0F) != 0x01) return 0.0f;      /* not cm */

    /* UnitsExp is a 4-bit signed exponent (-8..7 encoded as 0..15). */
    int exp = (int)(cap->UnitsExp & 0x0F);
    if (exp & 0x08) exp -= 16;

    /* millimeters per physical unit = (10^exp) cm * 10 mm/cm */
    float mm_per_phys = powf(10.0f, (float)exp) * 10.0f;

    float phys_range = (float)(cap->PhysicalMax - cap->PhysicalMin);
    float log_range  = (float)(cap->LogicalMax  - cap->LogicalMin);
    return (phys_range * mm_per_phys) / log_range;
}

static void expand_observed(int x, int y)
{
    if (!g_observed.known) {
        g_observed.min_x = g_observed.max_x = x;
        g_observed.min_y = g_observed.max_y = y;
        g_observed.known = 1;
        return;
    }
    if (x < g_observed.min_x) g_observed.min_x = x;
    if (x > g_observed.max_x) g_observed.max_x = x;
    if (y < g_observed.min_y) g_observed.min_y = y;
    if (y > g_observed.max_y) g_observed.max_y = y;
}

static DeviceInfo *get_device(HANDLE hDevice)
{
    for (int i = 0; i < g_device_count; ++i) {
        if (g_devices[i].hDevice == hDevice) {
            return &g_devices[i];
        }
    }
    if (g_device_count >= MAX_DEVICES) return NULL;

    UINT size = 0;
    GetRawInputDeviceInfoW(hDevice, RIDI_PREPARSEDDATA, NULL, &size);
    if (size == 0) return NULL;

    PHIDP_PREPARSED_DATA ppd = (PHIDP_PREPARSED_DATA)malloc(size);
    if (!ppd) return NULL;
    if (GetRawInputDeviceInfoW(hDevice, RIDI_PREPARSEDDATA, ppd, &size)
        == (UINT)-1) {
        free(ppd);
        return NULL;
    }

    HIDP_CAPS caps;
    if (HidP_GetCaps(ppd, &caps) != HIDP_STATUS_SUCCESS) {
        free(ppd);
        return NULL;
    }

    DeviceInfo *d = &g_devices[g_device_count++];
    d->hDevice = hDevice;
    d->ppd     = ppd;
    d->caps    = caps;

    learn_logical_bounds(d);
    return d;
}

static int is_tip_down(DeviceInfo *d, USHORT col, BYTE *rep, DWORD repSize)
{
    USAGE usages[16] = { 0 };
    ULONG count      = 16;
    if (HidP_GetUsages(HidP_Input, DIGITIZER_PAGE, col, usages, &count,
                       d->ppd, (PCHAR)rep, repSize) != HIDP_STATUS_SUCCESS) {
        return 0;
    }
    for (ULONG i = 0; i < count; ++i) {
        if (usages[i] == USAGE_TIP_SWITCH) return 1;
    }
    return 0;
}

static void parse_one_report(DeviceInfo *d, BYTE *rep, DWORD repSize)
{
    ULONG reported = 0;
    HidP_GetUsageValue(HidP_Input, DIGITIZER_PAGE, 0, USAGE_CONTACT_COUNT,
                       &reported, d->ppd, (PCHAR)rep, repSize);

    LatchContact contacts[LATCH_MAX_CONTACTS];
    int n = 0;
    int last_x = INT_MIN, last_y = INT_MIN;

    for (USHORT col = 0; col < d->caps.NumberLinkCollectionNodes
                         && n < LATCH_MAX_CONTACTS; ++col) {
        ULONG x = 0, y = 0, cid = 0;
        NTSTATUS sx = HidP_GetUsageValue(HidP_Input, GENERIC_DESKTOP_PAGE,
                                         col, USAGE_X, &x, d->ppd,
                                         (PCHAR)rep, repSize);
        NTSTATUS sy = HidP_GetUsageValue(HidP_Input, GENERIC_DESKTOP_PAGE,
                                         col, USAGE_Y, &y, d->ppd,
                                         (PCHAR)rep, repSize);
        if (sx != HIDP_STATUS_SUCCESS || sy != HIDP_STATUS_SUCCESS) {
            continue;
        }

        int tip = is_tip_down(d, col, rep, repSize);
        if (!tip && x == 0 && y == 0) continue; /* empty slot */
        if ((int)x == last_x && (int)y == last_y && n > 0) continue; /* mirror */
        last_x = (int)x;
        last_y = (int)y;

        HidP_GetUsageValue(HidP_Input, DIGITIZER_PAGE, col, USAGE_CONTACT_ID,
                           &cid, d->ppd, (PCHAR)rep, repSize);

        /* Only real touches teach the observed bounds. Hovering fingers
           (tip=0) sometimes report wild coordinates. */
        if (tip) {
            expand_observed((int)x, (int)y);
        }

        contacts[n].contact_id = (int)cid;
        contacts[n].x          = (int)x;
        contacts[n].y          = (int)y;
        contacts[n].tip_down   = tip;
        contacts[n].collection = (int)col;
        ++n;
    }

    if (g_cb) {
        g_cb(contacts, n, (int)reported, g_user);
    }
}

void latch_input_handle_wm_input(HRAWINPUT hri)
{
    UINT size = 0;
    GetRawInputData(hri, RID_INPUT, NULL, &size, sizeof(RAWINPUTHEADER));
    if (size == 0) return;

    BYTE *buf = (BYTE *)malloc(size);
    if (!buf) return;
    if (GetRawInputData(hri, RID_INPUT, buf, &size, sizeof(RAWINPUTHEADER))
        != size) {
        free(buf);
        return;
    }

    RAWINPUT *ri = (RAWINPUT *)buf;
    if (ri->header.dwType != RIM_TYPEHID) {
        free(buf);
        return;
    }

    DeviceInfo *d = get_device(ri->header.hDevice);
    if (!d) { free(buf); return; }

    BYTE  *rep   = ri->data.hid.bRawData;
    DWORD  rsize = ri->data.hid.dwSizeHid;
    DWORD  rcnt  = ri->data.hid.dwCount;
    for (DWORD r = 0; r < rcnt; ++r) {
        parse_one_report(d, rep + (r * rsize), rsize);
    }

    free(buf);
}

int latch_input_init(HWND hwnd, LatchInputCallback cb, void *user)
{
    g_cb   = cb;
    g_user = user;

    RAWINPUTDEVICE rid = { 0 };
    rid.usUsagePage = TOUCHPAD_USAGE_PAGE;
    rid.usUsage     = TOUCHPAD_USAGE;
    rid.dwFlags     = RIDEV_INPUTSINK;
    rid.hwndTarget  = hwnd;
    return RegisterRawInputDevices(&rid, 1, sizeof(rid)) ? 0 : (int)GetLastError();
}

LatchBounds latch_input_logical_bounds(void)  { return g_logical;  }
LatchBounds latch_input_observed_bounds(void) { return g_observed; }

void latch_input_reset_observed(void)
{
    g_observed.known = 0;
    g_observed.min_x = g_observed.max_x = 0;
    g_observed.min_y = g_observed.max_y = 0;
}

LatchPhysical latch_input_physical(void) { return g_physical; }

void latch_input_shutdown(void)
{
    for (int i = 0; i < g_device_count; ++i) {
        free(g_devices[i].ppd);
        g_devices[i].ppd = NULL;
    }
    g_device_count = 0;
    g_cb           = NULL;
    g_user         = NULL;
}
