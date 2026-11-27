/* Host test for SVOX Pico, US English.
 * usage: pico_say ARENA_BYTES LANG_DIR OUT.wav "text"
 * All of Pico's working memory comes from the ARENA_BYTES block.
 * Exit code 0 on success. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "picoapi.h"
#include "picoapid.h"

#define CHECK(call) do { pico_Status s_ = (call); if (s_ != PICO_OK) { \
    fprintf(stderr, "failed (%d): %s\n", (int)s_, #call); return 2; } } while (0)

static short pcm[16000 * 60];

static void put32(FILE *f, unsigned v) { fwrite(&v, 4, 1, f); }
static void put16(FILE *f, unsigned v) { fwrite(&v, 2, 1, f); }

int main(int argc, char **argv)
{
    static const char voice[] = "PicoVoice";
    static const char *files[2] = {"en-US_ta.bin", "en-US_lh0_sg.bin"};
    pico_System sys = 0;
    pico_Engine engine = 0;
    pico_Resource res[2];
    pico_Retstring name;
    char path[512];
    size_t arena_size, samples = 0;
    const pico_Char *text;
    pico_Int16 remaining, sent, got, type;
    pico_Status status;
    clock_t start;
    FILE *f;
    int i;

    if (argc != 5) return 1;
    arena_size = (size_t)strtoul(argv[1], 0, 10);
    CHECK(pico_initialize(malloc(arena_size), (pico_Uint32)arena_size, &sys));
    CHECK(pico_createVoiceDefinition(sys, (const pico_Char *)voice));
    for (i = 0; i < 2; i++) {
        snprintf(path, sizeof path, "%s/%s", argv[2], files[i]);
        CHECK(pico_loadResource(sys, (const pico_Char *)path, &res[i]));
        CHECK(pico_getResourceName(sys, res[i], name));
        CHECK(pico_addResourceToVoiceDefinition(sys,
              (const pico_Char *)voice, (const pico_Char *)name));
    }
    CHECK(pico_newEngine(sys, (const pico_Char *)voice, &engine));

    start = clock();
    text = (const pico_Char *)argv[4];
    remaining = (pico_Int16)(strlen(argv[4]) + 1); /* NUL flushes */
    while (remaining) {
        CHECK(pico_putTextUtf8(engine, text, remaining, &sent));
        text += sent;
        remaining -= sent;
        do {
            short chunk[256];
            got = 0;
            status = pico_getData(engine, chunk, sizeof chunk, &got, &type);
            if (status != PICO_STEP_BUSY && status != PICO_STEP_IDLE) {
                fprintf(stderr, "failed (%d): pico_getData\n", (int)status);
                return 2;
            }
            if (samples + got / 2 > sizeof pcm / 2) return 3;
            memcpy(pcm + samples, chunk, got);
            samples += got / 2;
        } while (status == PICO_STEP_BUSY);
    }

    f = fopen(argv[3], "wb");
    if (!f) return 4;
    fwrite("RIFF", 1, 4, f); put32(f, (unsigned)(36 + samples * 2));
    fwrite("WAVEfmt ", 1, 8, f); put32(f, 16); put16(f, 1); put16(f, 1);
    put32(f, 16000); put32(f, 32000); put16(f, 2); put16(f, 16);
    fwrite("data", 1, 4, f); put32(f, (unsigned)(samples * 2));
    fwrite(pcm, 2, samples, f);
    fclose(f);
    printf("%.2f s of audio, made in %.3f s\n", samples / 16000.0,
           (double)(clock() - start) / CLOCKS_PER_SEC);
    return samples ? 0 : 5;
}
