/* Turns a highlighted menu line into UTF-8 text for the synthesizer.
 * - drops the text menu's leading '*' and a trailing ".iso"
 * - reads '_' and '-' as spaces, and '.' too unless it is between digits
 * - removes '<' and '>', which Pico would treat as markup
 * Other extensions are kept, so "x.iso" and "x.img" still sound different. */
#ifndef SPEAKABLE_H
#define SPEAKABLE_H

#include <stddef.h>

static int sp_digit(unsigned short c) { return c >= '0' && c <= '9'; }
static unsigned short sp_lower(unsigned short c)
{
    return c >= 'A' && c <= 'Z' ? (unsigned short)(c + 32) : c;
}

/* 'out' must have room for at least 4 bytes. Returns the length written. */
static size_t speakable(const unsigned short *in, char *out, size_t room)
{
    size_t length = 0, i, n = 0;
    while (*in == '*' || *in == ' ') in++;
    /* The file browser's way up, shown as "<--  [../]". */
    for (i = 0; in[i]; i++)
        if (in[i] == '[' && in[i + 1] == '.' && in[i + 2] == '.' &&
            in[i + 3] == '/' && in[i + 4] == ']') {
            static const char parent[] = "Parent folder";
            for (n = 0; parent[n] && n + 1 < room; n++) out[n] = parent[n];
            out[n] = 0;
            return n;
        }
    while (in[length]) length++;
    if (length > 4 && in[length - 4] == '.' && sp_lower(in[length - 3]) == 'i' &&
        sp_lower(in[length - 2]) == 's' && sp_lower(in[length - 1]) == 'o')
        length -= 4;
    for (i = 0; i < length && n + 4 <= room; i++) {
        unsigned short c = in[i];
        if (c == '_' || c == '-' || c == '<' || c == '>' || c < ' ') c = ' ';
        if (c == '.' && !(i > 0 && i + 1 < length && sp_digit(in[i - 1]) &&
                          sp_digit(in[i + 1])))
            c = ' ';
        if (c == ' ' && (!n || out[n - 1] == ' ')) continue;
        if (c < 0x80) {
            out[n++] = (char)c;
        } else if (c < 0x800) {
            out[n++] = (char)(0xC0 | (c >> 6));
            out[n++] = (char)(0x80 | (c & 63));
        } else {
            out[n++] = (char)(0xE0 | (c >> 12));
            out[n++] = (char)(0x80 | ((c >> 6) & 63));
            out[n++] = (char)(0x80 | (c & 63));
        }
    }
    while (n && out[n - 1] == ' ') n--;
    out[n] = 0;
    return n;
}

#endif
