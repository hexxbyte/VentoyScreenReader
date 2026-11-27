#include <stdio.h>
#include <string.h>
#include "speakable.h"

static int check(const char *in, const char *want)
{
    unsigned short wide[256];
    char out[256];
    size_t i;
    for (i = 0; in[i]; i++) wide[i] = (unsigned char)in[i];
    wide[i] = 0;
    speakable(wide, out, sizeof out);
    printf("%s \"%s\" -> \"%s\"\n", strcmp(out, want) ? "FAIL" : "PASS", in, out);
    return strcmp(out, want) != 0;
}

int main(void)
{
    int failures = 0;
    failures += check("*alpha.iso", "alpha");
    failures += check("*ubuntu-24.04.1-desktop-amd64.ISO",
                      "ubuntu 24.04.1 desktop amd64");
    failures += check("memtest_v7.img", "memtest v7 img");
    failures += check("<speed>.iso", "speed");
    failures += check("* ", "");
    failures += check("*<--  [../]", "Parent folder");
    return failures;
}
