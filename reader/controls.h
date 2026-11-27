/* Key handling rules, volume levels and speech speeds. No UEFI dependencies.
 *
 * Control alone stops speech. This needs firmware that reports a modifier key
 * pressed by itself. '-' is quieter and '=' (or '+') is louder. '9' is slower
 * and '0' is faster. The boot menu does not see those keys. */
#ifndef CONTROLS_H
#define CONTROLS_H

#define SHIFT_VALID 0x80000000u
#define CTRL_KEYS 0x0000000Cu /* right and left Control */
#define TOGGLE_VALID 0x80
#define TOGGLE_EXPOSE 0x40 /* ask for modifier-only key presses */

#define VOLUME_MIN 1
#define VOLUME_MAX 10
#define VOLUME_DEFAULT 7

#define RATE_MIN 1
#define RATE_MAX 10
#define RATE_DEFAULT 3 /* Pico's normal speed */

/* Each speed level, as a percentage of Pico's normal speed. */
static const int rate_percent[RATE_MAX + 1] = {
    0, 70, 85, 100, 120, 140, 165, 190, 220, 260, 300};

/* Sample multiplier out of 32768: level 10 is full, each step is 4 dB. */
static const int volume_scale[VOLUME_MAX + 1] = {
    0, 521, 825, 1308, 2072, 3285, 5206, 8250, 13076, 20724, 32768};

enum key_action {
    KEY_PASS,        /* give the key to the boot menu */
    KEY_SWALLOW,     /* modifier only: the menu must not see it */
    KEY_STOP,        /* Control alone: stop speaking */
    KEY_VOLUME_UP,
    KEY_VOLUME_DOWN,
    KEY_FASTER,
    KEY_SLOWER
};

static enum key_action classify_key(unsigned short scan, unsigned short ch,
                                    unsigned int shift)
{
    if (!scan && !ch)
        return (shift & SHIFT_VALID) && (shift & CTRL_KEYS) ? KEY_STOP
                                                            : KEY_SWALLOW;
    /* With Control held it is some other shortcut, so let it through. */
    if ((shift & SHIFT_VALID) && (shift & CTRL_KEYS)) return KEY_PASS;
    if (!scan && (ch == '=' || ch == '+')) return KEY_VOLUME_UP;
    if (!scan && ch == '-') return KEY_VOLUME_DOWN;
    if (!scan && ch == '0') return KEY_FASTER;
    if (!scan && ch == '9') return KEY_SLOWER;
    return KEY_PASS;
}

#endif
