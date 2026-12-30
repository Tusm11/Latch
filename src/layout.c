/*
 * Latch layout - implementation.
 */

#include "layout.h"

#include <stdio.h>
#include <string.h>
#include <ctype.h>

/* Order must match LatchGridCell enum. */
static const char *CELL_KEYS[9] = {
    "TL", "T", "TR",
    "L",  "C", "R",
    "BL", "B", "BR",
};

LatchLayoutConfig latch_layout_defaults(void)
{
    LatchLayoutConfig c;
    c.cells[0] = LATCH_ACTION_MEDIA_PREV;        /* TL */
    c.cells[1] = LATCH_ACTION_MEDIA_PLAY_PAUSE;  /* T  */
    c.cells[2] = LATCH_ACTION_MEDIA_NEXT;        /* TR */
    c.cells[3] = LATCH_ACTION_VOLUME_DOWN;       /* L  */
    c.cells[4] = LATCH_ACTION_VOLUME_MUTE;       /* C  */
    c.cells[5] = LATCH_ACTION_VOLUME_UP;         /* R  */
    c.cells[6] = LATCH_ACTION_BRIGHTNESS_DOWN;   /* BL */
    c.cells[7] = LATCH_ACTION_TASK_VIEW;         /* B  */
    c.cells[8] = LATCH_ACTION_BRIGHTNESS_UP;     /* BR */
    return c;
}

/* Strip leading/trailing whitespace in place. */
static char *trim(char *s)
{
    while (*s && isspace((unsigned char)*s)) ++s;
    char *end = s + strlen(s);
    while (end > s && isspace((unsigned char)end[-1])) --end;
    *end = 0;
    return s;
}

static int cell_index_for(const char *key)
{
    for (int i = 0; i < 9; ++i) {
        if (_stricmp(CELL_KEYS[i], key) == 0) return i;
    }
    return -1;
}

int latch_layout_load_file(const char *path, LatchLayoutConfig *out)
{
    FILE *f = fopen(path, "r");
    if (!f) return 0;

    *out = latch_layout_defaults();  /* start with defaults; override as we read */

    char line[256];
    while (fgets(line, sizeof(line), f)) {
        char *s = trim(line);
        if (!*s || *s == '#' || *s == ';') continue;

        char *eq = strchr(s, '=');
        if (!eq) continue;
        *eq = 0;
        char *lhs = trim(s);
        char *rhs = trim(eq + 1);

        int ci = cell_index_for(lhs);
        if (ci < 0) continue;

        LatchActionId a = latch_action_from_key(rhs);
        out->cells[ci] = a;
    }
    fclose(f);
    return 1;
}

int latch_layout_save_file(const char *path, const LatchLayoutConfig *in)
{
    FILE *f = fopen(path, "w");
    if (!f) return 0;

    fprintf(f,
        "# Latch layout -- edit and restart latch.exe to apply.\n"
        "#\n"
        "# Each line maps one of the 9 grid cells to an action.\n"
        "# Cells:   TL  T  TR\n"
        "#          L   C  R\n"
        "#          BL  B  BR\n"
        "#\n"
        "# Available actions:\n"
        "#   none\n"
        "#   media_play_pause   media_next        media_prev        media_stop\n"
        "#   volume_up          volume_down       volume_mute\n"
        "#   brightness_up      brightness_down\n"
        "#   task_view          show_desktop      desktop_left      desktop_right\n"
        "#   copy               paste             cut\n"
        "\n");

    for (int i = 0; i < 9; ++i) {
        fprintf(f, "%-2s = %s\n", CELL_KEYS[i], latch_action_key(in->cells[i]));
    }
    fclose(f);
    return 1;
}
