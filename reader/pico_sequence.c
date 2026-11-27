/* Host reference: speaks several phrases with ONE Pico engine, like the boot
 * reader does, and prints a hash of each phrase's samples.
 * usage: pico_sequence LANG_DIR TEXT...
 * If PCM_DIR is set, each phrase's samples are also saved there as N.pcm. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "picoapi.h"

#define CHECK(call) do { if ((call) != PICO_OK) { \
    fprintf(stderr, "failed: %s\n", #call); return 2; } } while (0)

int main(int argc, char **argv)
{
    static const char voice[] = "PicoVoice";
    static const char *files[2] = {"en-US_ta.bin", "en-US_lh0_sg.bin"};
    pico_System sys = 0;
    pico_Engine engine = 0;
    pico_Resource resource;
    pico_Retstring name;
    char path[512];
    int i;

    if (argc < 3) return 1;
    CHECK(pico_initialize(calloc(1, 2500000), 2500000, &sys));
    CHECK(pico_createVoiceDefinition(sys, (const pico_Char *)voice));
    for (i = 0; i < 2; i++) {
        snprintf(path, sizeof path, "%s/%s", argv[1], files[i]);
        CHECK(pico_loadResource(sys, (const pico_Char *)path, &resource));
        CHECK(pico_getResourceName(sys, resource, name));
        CHECK(pico_addResourceToVoiceDefinition(sys,
              (const pico_Char *)voice, (const pico_Char *)name));
    }
    CHECK(pico_newEngine(sys, (const pico_Char *)voice, &engine));

    for (i = 2; i < argc; i++) {
        const pico_Char *text = (const pico_Char *)argv[i];
        pico_Int16 remaining = (pico_Int16)(strlen(argv[i]) + 1);
        unsigned hash = 2166136261u, count = 0;
        FILE *pcm = 0;
        if (getenv("PCM_DIR")) {
            snprintf(path, sizeof path, "%s/%d.pcm", getenv("PCM_DIR"), i - 2);
            if (!(pcm = fopen(path, "wb"))) return 3;
        }
        while (remaining) {
            pico_Int16 sent = 0, got, type;
            pico_Status status;
            CHECK(pico_putTextUtf8(engine, text, remaining, &sent));
            text += sent;
            remaining -= sent;
            do {
                unsigned short chunk[256];
                int n;
                got = 0;
                status = pico_getData(engine, chunk, sizeof chunk, &got, &type);
                if (status != PICO_STEP_BUSY && status != PICO_STEP_IDLE) return 2;
                if (pcm) fwrite(chunk, 1, (size_t)got, pcm);
                for (n = 0; n < got / 2; n++, count++)
                    hash = (hash ^ chunk[n]) * 16777619u;
            } while (status == PICO_STEP_BUSY);
        }
        if (pcm) fclose(pcm);
        printf("%u %u %s\n", count, hash, argv[i]);
    }
    return 0;
}
