/* Collects plain (not highlighted) console text, so that screens without a
 * menu, such as errors and help, can be read. No UEFI dependencies.
 * - box drawing and other symbols are skipped
 * - a line break ends a sentence
 * - '_', '<' and '>' become spaces ('<' would be Pico markup)
 * - runs of spaces and of repeated punctuation are collapsed */
#ifndef MESSAGE_H
#define MESSAGE_H

#include <stddef.h>

#define MSG_BYTES 1500
#define MSG_MIN 8 /* shorter scraps, such as echoed keys, are not messages */

typedef struct {
    char text[MSG_BYTES];
    size_t len;
    int line_ended;
} msg_state;

static void msg_reset(msg_state *m)
{
    m->len = 0;
    m->line_ended = 0;
    m->text[0] = 0;
}

static void msg_break(msg_state *m) { if (m->len) m->line_ended = 1; }

static int msg_is_punct(char c)
{
    return c == '.' || c == ',' || c == ':' || c == ';' || c == '!' ||
           c == '?' || c == '-' || c == '=' || c == '*' || c == '#';
}

static void msg_put(msg_state *m, char c)
{
    if (m->len + 1 >= MSG_BYTES) return;
    m->text[m->len++] = c;
    m->text[m->len] = 0;
}

static void msg_add(msg_state *m, unsigned short c)
{
    char out;
    if (c == '\n' || c == '\r') { msg_break(m); return; }
    if (c >= 0x2000) return;      /* box drawing, arrows, other scripts */
    if (c >= 0x80) return;        /* the English voice cannot say these */
    out = (char)c;
    if (c < ' ' || c == '_' || c == '<' || c == '>') out = ' ';
    if (m->line_ended && out != ' ') {
        while (m->len && m->text[m->len - 1] == ' ') m->len--;
        if (m->len && !msg_is_punct(m->text[m->len - 1])) msg_put(m, '.');
        msg_put(m, ' ');
        m->line_ended = 0;
    }
    if (out == ' ' && (!m->len || m->text[m->len - 1] == ' ')) return;
    if (msg_is_punct(out) && m->len && m->text[m->len - 1] == out) return;
    msg_put(m, out);
}

/* Worth reading: long enough and containing a word of at least three letters. */
static int msg_worth_reading(const msg_state *m)
{
    size_t i, letters = 0;
    if (m->len < MSG_MIN) return 0;
    for (i = 0; i < m->len; i++) {
        char c = (char)(m->text[i] | 32);
        letters = c >= 'a' && c <= 'z' ? letters + 1 : 0;
        if (letters >= 3) return 1;
    }
    return 0;
}

#endif
