/*
 * Latch Map - a tiny preview window.
 *
 * Shows your trackpad at its real aspect ratio with the 9 Latch cells
 * drawn over it, each labelled with its current action.
 *
 * Reads: ../src/latch_calibration.cfg  (for the aspect ratio)
 *        ../src/latch_layout.cfg       (for which action lives where)
 *
 * No interaction yet. This is just a visual confirmation of the layout
 * before the real settings UI is built.
 */

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>

/* --- state --- */

typedef struct { int min_x, max_x, min_y, max_y; int known; } Bounds;

/* Default aspect if no calibration file: 1.75 (common trackpad shape). */
static Bounds g_bounds = { 0, 1750, 0, 1000, 0 };

static const char *CELL_NAMES[9] = { "TL", "T", "TR",
                                     "L",  "C", "R",
                                     "BL", "B", "BR" };

/* Current action per cell, as raw config key. */
static char g_action[9][64] = {
    "media_prev", "media_play_pause", "media_next",
    "volume_down", "volume_mute", "volume_up",
    "brightness_down", "task_view", "brightness_up",
};

/* Pretty display name for common action keys. Fallback to the raw key. */
static const char *pretty_action(const char *key)
{
    struct { const char *k, *n; } t[] = {
        { "none",              "(empty)"       },
        { "media_play_pause",  "Play / Pause"  },
        { "media_next",        "Next track"    },
        { "media_prev",        "Prev track"    },
        { "media_stop",        "Stop"          },
        { "volume_up",         "Volume +"      },
        { "volume_down",       "Volume -"      },
        { "volume_mute",       "Mute"          },
        { "brightness_up",     "Brightness +"  },
        { "brightness_down",   "Brightness -"  },
        { "task_view",         "Task View"     },
        { "show_desktop",      "Show Desktop"  },
        { "desktop_left",      "Desktop Left"  },
        { "desktop_right",     "Desktop Right" },
        { "copy",              "Copy"          },
        { "paste",             "Paste"         },
        { "cut",               "Cut"           },
    };
    for (size_t i = 0; i < sizeof(t)/sizeof(t[0]); ++i) {
        if (_stricmp(key, t[i].k) == 0) return t[i].n;
    }
    return key;
}

/* --- file loading --- */

static void try_load_calib(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) return;
    int mnx = 0, mxx = 0, mny = 0, mxy = 0;
    if (fscanf(f, "min_x=%d\nmax_x=%d\nmin_y=%d\nmax_y=%d\n",
               &mnx, &mxx, &mny, &mxy) == 4) {
        g_bounds.min_x = mnx; g_bounds.max_x = mxx;
        g_bounds.min_y = mny; g_bounds.max_y = mxy;
        g_bounds.known = 1;
    }
    fclose(f);
}

static char *trim(char *s)
{
    while (*s && isspace((unsigned char)*s)) ++s;
    char *end = s + strlen(s);
    while (end > s && isspace((unsigned char)end[-1])) --end;
    *end = 0;
    return s;
}

static int cell_index(const char *k)
{
    for (int i = 0; i < 9; ++i) {
        if (_stricmp(CELL_NAMES[i], k) == 0) return i;
    }
    return -1;
}

static void try_load_layout(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        char *s = trim(line);
        if (!*s || *s == '#' || *s == ';') continue;
        char *eq = strchr(s, '=');
        if (!eq) continue;
        *eq = 0;
        char *k = trim(s);
        char *v = trim(eq + 1);
        int idx = cell_index(k);
        if (idx < 0) continue;
        strncpy(g_action[idx], v, 63);
        g_action[idx][63] = 0;
    }
    fclose(f);
}

/* --- window + drawing --- */

static HFONT g_font_cell = NULL;
static HFONT g_font_action = NULL;

static void paint(HWND hwnd, HDC hdc)
{
    RECT rc; GetClientRect(hwnd, &rc);

    /* Background */
    HBRUSH bg = CreateSolidBrush(RGB(248, 249, 252));
    FillRect(hdc, &rc, bg);
    DeleteObject(bg);

    /* Compute pad rectangle inside the window, preserving aspect. */
    int pad = 28;
    int avail_w = rc.right - pad * 2;
    int avail_h = rc.bottom - pad * 2;
    if (avail_w < 60 || avail_h < 60) return;

    float pad_aspect = 1.75f;
    if (g_bounds.max_x - g_bounds.min_x > 0 && g_bounds.max_y - g_bounds.min_y > 0) {
        pad_aspect = (float)(g_bounds.max_x - g_bounds.min_x) /
                     (float)(g_bounds.max_y - g_bounds.min_y);
    }
    float win_aspect = (float)avail_w / (float)avail_h;
    int pw, ph;
    if (win_aspect > pad_aspect) {
        ph = avail_h;
        pw = (int)(ph * pad_aspect);
    } else {
        pw = avail_w;
        ph = (int)(pw / pad_aspect);
    }
    int px = (rc.right - pw) / 2;
    int py = (rc.bottom - ph) / 2;

    /* Trackpad body */
    HBRUSH white = CreateSolidBrush(RGB(255, 255, 255));
    RECT pad_rc = { px, py, px + pw, py + ph };
    FillRect(hdc, &pad_rc, white);
    DeleteObject(white);

    HPEN border = CreatePen(PS_SOLID, 2, RGB(190, 196, 210));
    HPEN gridln = CreatePen(PS_SOLID, 1, RGB(220, 225, 235));
    HBRUSH nullb = (HBRUSH)GetStockObject(NULL_BRUSH);
    SelectObject(hdc, border);
    SelectObject(hdc, nullb);
    Rectangle(hdc, px, py, px + pw, py + ph);

    SelectObject(hdc, gridln);
    int cw = pw / 3;
    int ch = ph / 3;
    for (int i = 1; i < 3; ++i) {
        MoveToEx(hdc, px + i * cw, py, NULL);
        LineTo(hdc, px + i * cw, py + ph);
        MoveToEx(hdc, px, py + i * ch, NULL);
        LineTo(hdc, px + pw, py + i * ch);
    }
    DeleteObject(border);
    DeleteObject(gridln);

    /* Labels in each cell. */
    SetBkMode(hdc, TRANSPARENT);
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) {
            int idx = r * 3 + c;
            int cx = px + c * cw;
            int cy = py + r * ch;

            /* Cell code (TL, T, TR, ...) small, top-left of cell */
            SelectObject(hdc, g_font_cell);
            SetTextColor(hdc, RGB(150, 155, 170));
            RECT code_rc = { cx + 8, cy + 6, cx + cw - 8, cy + 24 };
            DrawTextA(hdc, CELL_NAMES[idx], -1, &code_rc, DT_LEFT | DT_TOP);

            /* Action pretty name, centered */
            SelectObject(hdc, g_font_action);
            SetTextColor(hdc, RGB(50, 55, 70));
            RECT act_rc = { cx + 4, cy + 4, cx + cw - 4, cy + ch - 4 };
            DrawTextA(hdc, pretty_action(g_action[idx]), -1, &act_rc,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
    }

    /* Status strip at the bottom */
    char status[256];
    if (g_bounds.known) {
        snprintf(status, sizeof(status),
                 "Trackpad: %d x %d units.  Hold Right Ctrl, tap a cell.",
                 g_bounds.max_x - g_bounds.min_x,
                 g_bounds.max_y - g_bounds.min_y);
    } else {
        snprintf(status, sizeof(status),
                 "No calibration found. Run latch.exe and calibrate first.");
    }
    SelectObject(hdc, g_font_cell);
    SetTextColor(hdc, RGB(120, 125, 140));
    RECT bar = { 0, rc.bottom - 24, rc.right, rc.bottom - 6 };
    DrawTextA(hdc, status, -1, &bar, DT_CENTER | DT_SINGLELINE);
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            paint(hwnd, hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_SIZE:
            InvalidateRect(hwnd, NULL, TRUE);
            return 0;
        case WM_ERASEBKGND:
            return 1;  /* we paint everything ourselves */
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int main(void)
{
    /* Try a few relative paths so you can run the exe from a few places. */
    try_load_calib("..\\src\\latch_calibration.cfg");
    try_load_calib("latch_calibration.cfg");
    try_load_layout("..\\src\\latch_layout.cfg");
    try_load_layout("latch_layout.cfg");

    HINSTANCE hInst = GetModuleHandleW(NULL);

    WNDCLASSW wc = { 0 };
    wc.lpfnWndProc   = wnd_proc;
    wc.hInstance     = hInst;
    wc.lpszClassName = L"LatchMap";
    wc.hCursor       = LoadCursorW(NULL, IDC_ARROW);
    RegisterClassW(&wc);

    g_font_cell = CreateFontW(13, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                              DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                              CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    g_font_action = CreateFontW(15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");

    /* Pick a window size that honors the trackpad aspect. */
    int target_w = 720;
    float asp = 1.75f;
    if (g_bounds.known) {
        asp = (float)(g_bounds.max_x - g_bounds.min_x) /
              (float)(g_bounds.max_y - g_bounds.min_y);
    }
    int pad_display_h = (int)((float)(target_w - 60) / asp);
    int win_h = pad_display_h + 100;  /* room for title + status */

    HWND hwnd = CreateWindowExW(
        0, L"LatchMap", L"Latch -- Trackpad Map",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, target_w, win_h,
        NULL, NULL, hInst, NULL);
    if (!hwnd) {
        fprintf(stderr, "CreateWindow failed: %lu\n", GetLastError());
        return 1;
    }
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    DeleteObject(g_font_cell);
    DeleteObject(g_font_action);
    return 0;
}
