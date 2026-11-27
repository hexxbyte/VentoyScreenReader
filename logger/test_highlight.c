/* Host test: simulates a menu drawing one character at a time. */
#include <stdio.h>
#include <string.h>
#include "highlight.h"

static char got[2048];

static void record(size_t row, size_t attr, const hl_char *t)
{
    size_t n = strlen(got);
    n += (size_t)sprintf(got + n, "%u:%u:", (unsigned)row, (unsigned)attr);
    for (; *t; t++) got[n++] = (char)*t;
    got[n++] = '|';
    got[n] = 0;
}

static void type(hl_state *s, const char *text)
{
    for (; *text; text++) {
        hl_char one[2] = {(hl_char)*text, 0};
        hl_output(s, one);
    }
}

static void draw(hl_state *s, size_t row, size_t attr, const char *text)
{
    hl_set_row(s, row);
    hl_set_attr(s, attr);
    type(s, text);
}

static int check(const char *name, const char *want)
{
    int ok = strcmp(got, want) == 0;
    printf("%s %s (got \"%s\")\n", ok ? "PASS" : "FAIL", name, got);
    got[0] = 0;
    return !ok;
}

int main(void)
{
    static hl_state s;
    int failures = 0;
    s.emit = record;

    draw(&s, 4, 0x70, " ubuntu.iso      ");
    draw(&s, 5, 0x07, " windows.iso     ");
    failures += check("first selection", "4:112:ubuntu.iso|");

    draw(&s, 4, 0x07, " ubuntu.iso      ");
    draw(&s, 5, 0x70, " windows.iso     ");
    hl_set_row(&s, 20);
    failures += check("move down", "5:112:windows.iso|");

    draw(&s, 6, 0x07, "plain text");
    hl_clear(&s);
    failures += check("no highlight", "");

    draw(&s, 7, 0x70, "last.iso");
    hl_set_attr(&s, 0x07);
    failures += check("flush on color change", "7:112:last.iso|");

    return failures;
}
