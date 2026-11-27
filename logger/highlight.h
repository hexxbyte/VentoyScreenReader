/* Finds highlighted text in a stream of text console calls.
 * A highlight is any run of text drawn with a non-black background.
 * No UEFI or C library dependencies, so it can be tested on the host. */
#ifndef HIGHLIGHT_H
#define HIGHLIGHT_H

#include <stddef.h>

#define HL_MAX 512

typedef unsigned short hl_char; /* UCS-2, as used by UEFI */
typedef void (*hl_emit_fn)(size_t row, size_t attr, const hl_char *text);

typedef struct {
    hl_char text[HL_MAX + 1];
    size_t len, attr, row, run_row, run_attr;
    hl_emit_fn emit;
} hl_state;

/* Report the current run, if it contains anything but padding. */
static void hl_flush(hl_state *s)
{
    size_t start = 0, end = s->len;
    s->len = 0;
    while (start < end && s->text[start] == ' ') start++;
    while (end > start && s->text[end - 1] == ' ') end--;
    if (start == end) return;
    s->text[end] = 0;
    s->emit(s->run_row, s->run_attr, s->text + start);
}

static void hl_set_attr(hl_state *s, size_t attr)
{
    if (attr != s->attr) hl_flush(s);
    s->attr = attr;
}

static void hl_set_row(hl_state *s, size_t row)
{
    if (row != s->row) hl_flush(s);
    s->row = row;
}

static void hl_clear(hl_state *s)
{
    hl_flush(s);
    s->row = 0;
}

static void hl_output(hl_state *s, const hl_char *p)
{
    for (; *p; p++) {
        if (*p == '\n') { hl_flush(s); s->row++; continue; }
        if (*p == '\r') { hl_flush(s); continue; }
        if (!(s->attr & 0x70)) continue;   /* black background */
        if (*p >= 0x2500 && *p <= 0x25FF) continue; /* borders, arrows */
        if (!s->len) { s->run_row = s->row; s->run_attr = s->attr; }
        if (s->len < HL_MAX) s->text[s->len++] = *p;
    }
}

#endif
