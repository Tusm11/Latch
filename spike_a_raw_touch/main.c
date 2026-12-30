/*
 * Latch - Spike A: Raw Touch Input
 *
 * Goal: prove we can read per-finger X/Y/contact-id/tip-switch from the
 * Precision Touchpad via Raw Input + HID API.
 *
 * Run: build.bat, then spike_a.exe. Touch the trackpad. Watch stdout.
 *
 * What this does:
 *   1. Creates a hidden message-only window.
 *   2. Registers Raw Input for the Precision Touchpad (usage page 0x0D,
 *      usage 0x05).
 *   3. On every WM_INPUT, parses the HID report using the device's
 *      preparsed data and prints each finger's state.
 *
 * What this does NOT do: no cursor suppression, no modifier key, no UI.
 * Just raw data to stdout.
 */

#include <windows.h>
#include <hidsdi.h>
#include <stdio.h>
#include <stdlib.h>

/* HID usage page / usage for a Precision Touchpad (top-level). */
#define TOUCHPAD_USAGE_PAGE 0x0D
#define TOUCHPAD_USAGE      0x05

/* Usages we care about inside each report. */
#define GENERIC_DESKTOP_PAGE 0x01
#define DIGITIZER_PAGE       0x0D
#define USAGE_X              0x30 /* on Generic Desktop page */
#define USAGE_Y              0x31 /* on Generic Desktop page */
#define USAGE_TIP_SWITCH     0x42 /* on Digitizer page (button-like) */
#define USAGE_CONTACT_ID     0x51 /* on Digitizer page */
#define USAGE_CONTACT_COUNT  0x54 /* on Digitizer page (top-level) */

#define MAX_DEVICES 8

/* Cached per-device state. Preparsed data doesn't change, so parse once. */
typedef struct {
    HANDLE                hDevice;
    PHIDP_PREPARSED_DATA  ppd;
    HIDP_CAPS             caps;
} DeviceInfo;

static DeviceInfo g_devices[MAX_DEVICES];
static int        g_deviceCount = 0;

/* Look up a device by handle, or cache a new one. Returns NULL on failure. */
static DeviceInfo *get_device(HANDLE hDevice)
{
    for (int i = 0; i < g_deviceCount; ++i) {
        if (g_devices[i].hDevice == hDevice) {
            return &g_devices[i];
        }
    }
    if (g_deviceCount >= MAX_DEVICES) {
        return NULL;
    }

    UINT size = 0;
    GetRawInputDeviceInfoW(hDevice, RIDI_PREPARSEDDATA, NULL, &size);
    if (size == 0) {
        return NULL;
    }

    PHIDP_PREPARSED_DATA ppd = (PHIDP_PREPARSED_DATA)malloc(size);
    if (!ppd) {
        return NULL;
    }
    if (GetRawInputDeviceInfoW(hDevice, RIDI_PREPARSEDDATA, ppd, &size) == (UINT)-1) {
        free(ppd);
        return NULL;
    }

    HIDP_CAPS caps;
    if (HidP_GetCaps(ppd, &caps) != HIDP_STATUS_SUCCESS) {
        free(ppd);
        return NULL;
    }

    DeviceInfo *d = &g_devices[g_deviceCount++];
    d->hDevice = hDevice;
    d->ppd     = ppd;
    d->caps    = caps;

    printf("[device cached] handle=%p  collections=%u\n",
           (void *)hDevice, (unsigned)caps.NumberLinkCollectionNodes);
    fflush(stdout);
    return d;
}

/* Check whether a given usage is currently pressed (tip switch). */
static int is_tip_down(DeviceInfo *d, USHORT linkCol, BYTE *report, DWORD reportSize)
{
    USAGE usages[16] = { 0 };
    ULONG count      = 16;
    NTSTATUS st      = HidP_GetUsages(HidP_Input, DIGITIZER_PAGE, linkCol,
                                      usages, &count, d->ppd,
                                      (PCHAR)report, reportSize);
    if (st != HIDP_STATUS_SUCCESS) {
        return 0;
    }
    for (ULONG i = 0; i < count; ++i) {
        if (usages[i] == USAGE_TIP_SWITCH) {
            return 1;
        }
    }
    return 0;
}

/* Parse one HID report and print each finger we can see. */
static void parse_report(DeviceInfo *d, BYTE *report, DWORD reportSize)
{
    ULONG contactCount = 0;
    HidP_GetUsageValue(HidP_Input, DIGITIZER_PAGE, 0, USAGE_CONTACT_COUNT,
                       &contactCount, d->ppd, (PCHAR)report, reportSize);

    int printed = 0;
    for (USHORT col = 0; col < d->caps.NumberLinkCollectionNodes; ++col) {
        ULONG x = 0, y = 0, cid = 0;
        NTSTATUS sx = HidP_GetUsageValue(HidP_Input, GENERIC_DESKTOP_PAGE, col,
                                         USAGE_X, &x, d->ppd,
                                         (PCHAR)report, reportSize);
        NTSTATUS sy = HidP_GetUsageValue(HidP_Input, GENERIC_DESKTOP_PAGE, col,
                                         USAGE_Y, &y, d->ppd,
                                         (PCHAR)report, reportSize);
        if (sx != HIDP_STATUS_SUCCESS || sy != HIDP_STATUS_SUCCESS) {
            continue; /* not a finger collection */
        }
        HidP_GetUsageValue(HidP_Input, DIGITIZER_PAGE, col, USAGE_CONTACT_ID,
                           &cid, d->ppd, (PCHAR)report, reportSize);

        int tip = is_tip_down(d, col, report, reportSize);

        if (!printed) {
            printf("--- report (contacts=%u) ---\n", (unsigned)contactCount);
            printed = 1;
        }
        printf("  finger col=%-2u  cid=%-3u  x=%-5u  y=%-5u  tip=%d\n",
               (unsigned)col, (unsigned)cid, (unsigned)x, (unsigned)y, tip);
    }
    if (printed) {
        fflush(stdout);
    }
}

static void handle_raw_input(HRAWINPUT hRawInput)
{
    UINT size = 0;
    GetRawInputData(hRawInput, RID_INPUT, NULL, &size, sizeof(RAWINPUTHEADER));
    if (size == 0) {
        return;
    }

    BYTE *buf = (BYTE *)malloc(size);
    if (!buf) {
        return;
    }
    if (GetRawInputData(hRawInput, RID_INPUT, buf, &size,
                        sizeof(RAWINPUTHEADER)) != size) {
        free(buf);
        return;
    }

    RAWINPUT *ri = (RAWINPUT *)buf;
    if (ri->header.dwType != RIM_TYPEHID) {
        free(buf);
        return;
    }

    DeviceInfo *d = get_device(ri->header.hDevice);
    if (!d) {
        free(buf);
        return;
    }

    /* A single WM_INPUT can batch multiple reports back-to-back. */
    BYTE  *report      = ri->data.hid.bRawData;
    DWORD  reportSize  = ri->data.hid.dwSizeHid;
    DWORD  reportCount = ri->data.hid.dwCount;
    for (DWORD r = 0; r < reportCount; ++r) {
        parse_report(d, report + (r * reportSize), reportSize);
    }

    free(buf);
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (msg == WM_INPUT) {
        handle_raw_input((HRAWINPUT)lParam);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int main(void)
{
    WNDCLASSW wc = { 0 };
    wc.lpfnWndProc   = wnd_proc;
    wc.hInstance     = GetModuleHandleW(NULL);
    wc.lpszClassName = L"LatchSpikeA";
    if (!RegisterClassW(&wc)) {
        fprintf(stderr, "RegisterClass failed: %lu\n", GetLastError());
        return 1;
    }

    /* Message-only window: invisible, no taskbar, still receives messages. */
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Latch Spike A",
                                0, 0, 0, 0, 0,
                                HWND_MESSAGE, NULL, wc.hInstance, NULL);
    if (!hwnd) {
        fprintf(stderr, "CreateWindow failed: %lu\n", GetLastError());
        return 1;
    }

    RAWINPUTDEVICE rid = { 0 };
    rid.usUsagePage = TOUCHPAD_USAGE_PAGE;
    rid.usUsage     = TOUCHPAD_USAGE;
    rid.dwFlags     = RIDEV_INPUTSINK; /* receive even when not focused */
    rid.hwndTarget  = hwnd;
    if (!RegisterRawInputDevices(&rid, 1, sizeof(rid))) {
        fprintf(stderr, "RegisterRawInputDevices failed: %lu\n", GetLastError());
        fprintf(stderr, "(This usually means no Precision Touchpad is "
                        "present, or another process has an exclusive grab.)\n");
        return 1;
    }

    printf("Latch Spike A -- Raw Touch Input\n");
    printf("Touch your trackpad. Each report prints the fingers it sees.\n");
    printf("Ctrl+C to quit.\n\n");
    fflush(stdout);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
