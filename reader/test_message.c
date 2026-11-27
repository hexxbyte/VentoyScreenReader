#include <stdio.h>
#include <string.h>
#include "message.h"

static int check(const char *in, const char *want, int worth)
{
    static msg_state m;
    const char *p;
    int ok;
    msg_reset(&m);
    for (p = in; *p; p++) msg_add(&m, (unsigned char)*p);
    ok = !strcmp(m.text, want) && msg_worth_reading(&m) == worth;
    printf("%s message \"%s\" (read: %d)\n", ok ? "PASS" : "FAIL", m.text,
           msg_worth_reading(&m));
    return !ok;
}

int main(void)
{
    int failures = 0;
    failures += check("\r\n\nNo bootfile found for UEFI!\r\nMaybe the image does not support x64 UEFI\r\n",
                      "No bootfile found for UEFI! Maybe the image does not support x64 UEFI", 1);
    failures += check("ventoy_grub.cfg NOT exist.\npress   Enter key to exit ......",
                      "ventoy grub.cfg NOT exist. press Enter key to exit .", 1);
    failures += check("P", "P", 0);
    failures += check("---------- 12:34 ----", "- 12:34 -", 0);
    failures += check("<speed level>", "speed level ", 1);
    return failures;
}
