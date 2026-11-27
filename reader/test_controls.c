#include <stdio.h>
#include "controls.h"

static int check(const char *name, enum key_action got, enum key_action want)
{
    printf("%s key %s\n", got == want ? "PASS" : "FAIL", name);
    return got != want;
}

int main(void)
{
    int f = 0, i;
    f += check("left Control alone", classify_key(0, 0, SHIFT_VALID | 8), KEY_STOP);
    f += check("right Control alone", classify_key(0, 0, SHIFT_VALID | 4), KEY_STOP);
    f += check("Shift alone", classify_key(0, 0, SHIFT_VALID | 1), KEY_SWALLOW);
    f += check("Control+M", classify_key(0, 'm', SHIFT_VALID | 8), KEY_PASS);
    f += check("Up", classify_key(1, 0, SHIFT_VALID), KEY_PASS);
    f += check("Enter", classify_key(0, 13, SHIFT_VALID), KEY_PASS);
    f += check("minus", classify_key(0, '-', 0), KEY_VOLUME_DOWN);
    f += check("equals", classify_key(0, '=', 0), KEY_VOLUME_UP);
    f += check("plus", classify_key(0, '+', SHIFT_VALID | 1), KEY_VOLUME_UP);
    f += check("Control+minus", classify_key(0, '-', SHIFT_VALID | 8), KEY_PASS);
    f += check("nine", classify_key(0, '9', 0), KEY_SLOWER);
    f += check("zero", classify_key(0, '0', 0), KEY_FASTER);
    f += check("Control+nine", classify_key(0, '9', SHIFT_VALID | 8), KEY_PASS);
    f += check("Shift+nine, typing (", classify_key(0, '(', SHIFT_VALID | 1), KEY_PASS);
    f += check("eight", classify_key(0, '8', 0), KEY_PASS);
    for (i = VOLUME_MIN; i < VOLUME_MAX; i++)
        if (volume_scale[i] >= volume_scale[i + 1]) f++;
    printf("%s volume levels rise\n", f ? "FAIL" : "PASS");
    for (i = RATE_MIN; i < RATE_MAX; i++)
        if (rate_percent[i] >= rate_percent[i + 1]) f++;
    if (rate_percent[RATE_DEFAULT] != 100) f++;
    printf("%s speeds rise and the default is normal\n", f ? "FAIL" : "PASS");
    return f;
}
