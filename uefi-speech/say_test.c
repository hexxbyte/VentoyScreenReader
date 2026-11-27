/* UEFI test: speak one phrase with SVOX Pico through \AudioDxe.efi.
 * The raw 16 kHz speech also goes to I/O port 0xE9 as hex, so it can be
 * compared with the Windows build. For virtual machine testing. */
#include <string.h>
#include "picoapi.h"

typedef unsigned long long UINTN;
typedef UINTN EFI_STATUS;
typedef void *EFI_HANDLE;
typedef unsigned short CHAR16;
typedef unsigned char UINT8;
typedef struct { unsigned int a; unsigned short b, c; UINT8 d[8]; } EFI_GUID;

typedef struct TEXT_OUT TEXT_OUT;
struct TEXT_OUT {
    void *Reset;
    EFI_STATUS (*OutputString)(TEXT_OUT *, CHAR16 *);
};

typedef struct {
    char Hdr[24];
    void *s0[5];
    EFI_STATUS (*AllocatePool)(int, UINTN, void **);
    EFI_STATUS (*FreePool)(void *);
    void *s7[9];
    EFI_STATUS (*HandleProtocol)(EFI_HANDLE, EFI_GUID *, void **);
    void *s17[5];
    EFI_STATUS (*LoadImage)(UINT8, EFI_HANDLE, void *, void *, UINTN,
                            EFI_HANDLE *);
    EFI_STATUS (*StartImage)(EFI_HANDLE, UINTN *, CHAR16 **);
    void *s24[4];
    EFI_STATUS (*Stall)(UINTN);
    void *s29;
    EFI_STATUS (*ConnectController)(EFI_HANDLE, EFI_HANDLE *, void *, UINT8);
    void *s31[5];
    EFI_STATUS (*LocateHandleBuffer)(int, EFI_GUID *, void *, UINTN *,
                                     EFI_HANDLE **);
} BOOT_SERVICES;

typedef struct {
    char Hdr[24];
    void *vendor;
    UINTN revision;
    void *in_handle, *con_in, *out_handle;
    TEXT_OUT *ConOut;
    void *err_handle, *std_err, *runtime;
    BOOT_SERVICES *BootServices;
} SYSTEM_TABLE;

typedef struct {
    unsigned int Revision;
    EFI_HANDLE ParentHandle;
    SYSTEM_TABLE *SystemTable;
    EFI_HANDLE DeviceHandle;
} LOADED_IMAGE;

typedef struct {
    int Type, SupportedBits, SupportedFreqs, Device, Location, Surface;
} AUDIO_PORT;

typedef struct AUDIO_IO AUDIO_IO;
struct AUDIO_IO {
    UINTN Revision;
    EFI_STATUS (*GetOutputs)(AUDIO_IO *, AUDIO_PORT **, UINTN *);
    void *RawGainToDecibels;
    EFI_STATUS (*SetupPlayback)(AUDIO_IO *, UINTN mask, signed char gain,
                                int freq, int bits, UINT8 channels,
                                UINTN delay_ms);
    EFI_STATUS (*StartPlayback)(AUDIO_IO *, void *, UINTN, UINTN);
};

#define AUDIO_REVISION 4
#define FREQ_48K (1 << 6)
#define BITS_16 (1 << 1)
#define GAIN_DB (-12)

static EFI_GUID loaded_image_guid =
    {0x5B1B31A1, 0x9562, 0x11d2, {0x8E,0x3F,0x00,0xA0,0xC9,0x69,0x72,0x3B}};
static EFI_GUID device_path_guid =
    {0x09576e91, 0x6d3f, 0x11d2, {0x8E,0x39,0x00,0xA0,0xC9,0x69,0x72,0x3B}};
static EFI_GUID audio_guid =
    {0x22266891, 0x2032, 0x4BAE, {0xB7,0xB5,0x43,0x74,0xE7,0x32,0x09,0x49}};

#define DRIVER_PATH L"\\AudioDxe.efi"

#ifndef PHRASE
#define PHRASE "Ubuntu 24.04 desktop, A M D 64."
#endif

#define ARENA_BYTES 2500000
#define MAX_SPEECH (16000 * 15)
#define TAIL_16K 1600 /* 0.1 s of silence so the last word isn't clipped */
static short speech[MAX_SPEECH + TAIL_16K];
static short samples[(MAX_SPEECH + TAIL_16K) * 3 * 2]; /* 48 kHz stereo */
static SYSTEM_TABLE *st;

static void debug_byte(char c)
{
    __asm__ volatile("outb %0, $0xE9" : : "a"((UINT8)c));
}

static void say(const char *s)
{
    CHAR16 wide[2] = {0, 0};
    for (; *s; s++) {
        debug_byte(*s);
        if (*s == '\n') { wide[0] = '\r'; st->ConOut->OutputString(st->ConOut, wide); }
        wide[0] = (UINT8)*s;
        st->ConOut->OutputString(st->ConOut, wide);
    }
}

static void say_value(const char *label, UINTN v)
{
    char buf[24];
    int i = 22;
    buf[22] = '\n';
    buf[23] = 0;
    do { buf[--i] = (char)('0' + v % 10); v /= 10; } while (v);
    say(label);
    say(buf + i);
}

static void dump_speech(UINTN count)
{
    static const char hex[] = "0123456789abcdef";
    UINTN i;
    for (i = 0; i < count; i++) {
        unsigned v = (unsigned short)speech[i];
        if (i % 32 == 0) { debug_byte('\n'); debug_byte('P'); debug_byte(':'); }
        debug_byte(hex[(v >> 12) & 15]); debug_byte(hex[(v >> 8) & 15]);
        debug_byte(hex[(v >> 4) & 15]); debug_byte(hex[v & 15]);
    }
    debug_byte('\n');
}

#define PICO(call) do { int s_ = (call); if (s_ != PICO_OK) { \
    say_value("FAIL Pico at source line ", __LINE__); \
    say_value("FAIL Pico code magnitude ", (UINTN)(s_ < 0 ? -s_ : s_)); \
    return 0; } } while (0)

/* Returns the number of 16 kHz samples, or 0 on failure. */
static UINTN synthesize(const char *phrase, void *arena)
{
    static const char voice[] = "PicoVoice";
    static const char *files[2] = {"en-US_ta.bin", "en-US_lh0_sg.bin"};
    pico_System sys = 0;
    pico_Engine engine = 0;
    pico_Resource res[2];
    pico_Retstring name;
    const pico_Char *text = (const pico_Char *)phrase;
    pico_Int16 remaining = 1, sent, got, type;
    UINTN count = 0;
    int i, status;

    PICO(pico_initialize(arena, ARENA_BYTES, &sys));
    PICO(pico_createVoiceDefinition(sys, (const pico_Char *)voice));
    for (i = 0; i < 2; i++) {
        PICO(pico_loadResource(sys, (const pico_Char *)files[i], &res[i]));
        PICO(pico_getResourceName(sys, res[i], name));
        PICO(pico_addResourceToVoiceDefinition(sys,
             (const pico_Char *)voice, (const pico_Char *)name));
    }
    PICO(pico_newEngine(sys, (const pico_Char *)voice, &engine));
    say("SPEECH: voice loaded\n");

    while (phrase[remaining - 1]) remaining++; /* includes the final NUL */
    while (remaining) {
        PICO(pico_putTextUtf8(engine, text, remaining, &sent));
        text += sent;
        remaining -= sent;
        do {
            short chunk[256];
            int n;
            got = 0;
            status = pico_getData(engine, chunk, sizeof(chunk), &got, &type);
            if (status != PICO_STEP_BUSY && status != PICO_STEP_IDLE) {
                say("FAIL pico_getData\n");
                return 0;
            }
            if (count + got / 2 > MAX_SPEECH) { say("FAIL too long\n"); return 0; }
            for (n = 0; n < got / 2; n++) speech[count + n] = chunk[n];
            count += got / 2;
        } while (status == PICO_STEP_BUSY);
    }
    return count;
}

/* 16 kHz mono to 48 kHz stereo by straight-line interpolation. */
static UINTN to_48k_stereo(UINTN count)
{
    UINTN i, k, out = 0;
    for (i = 0; i < count; i++) {
        int a = speech[i], b = i + 1 < count ? speech[i + 1] : 0;
        for (k = 0; k < 3; k++) {
            short v = (short)(a + (b - a) * (int)k / 3);
            samples[out++] = v;
            samples[out++] = v;
        }
    }
    return out * sizeof(short);
}

static EFI_STATUS load_driver(EFI_HANDLE image)
{
    static UINT8 path[1024];
    BOOT_SERVICES *bs = st->BootServices;
    LOADED_IMAGE *loaded = 0;
    UINT8 *device = 0;
    UINTN used = 0, i, name_bytes = sizeof(DRIVER_PATH);
    EFI_HANDLE driver = 0;
    EFI_STATUS status;

    status = bs->HandleProtocol(image, &loaded_image_guid, (void **)&loaded);
    if (status) return status;
    status = bs->HandleProtocol(loaded->DeviceHandle, &device_path_guid,
                                (void **)&device);
    if (status) return status;
    while (!(device[0] == 0x7F && device[1] == 0xFF)) {
        UINTN len = device[2] | ((UINTN)device[3] << 8);
        if (len < 4 || used + len + name_bytes + 8 > sizeof(path)) return 1;
        for (i = 0; i < len; i++) path[used++] = device[i];
        device += len;
    }
    path[used++] = 4; path[used++] = 4;
    path[used++] = (UINT8)(name_bytes + 4); path[used++] = 0;
    for (i = 0; i < name_bytes; i++)
        path[used++] = ((const UINT8 *)DRIVER_PATH)[i];
    path[used++] = 0x7F; path[used++] = 0xFF;
    path[used++] = 4; path[used++] = 0;

    status = bs->LoadImage(0, image, path, 0, 0, &driver);
    if (status) return status;
    return bs->StartImage(driver, 0, 0);
}

EFI_STATUS efi_main(EFI_HANDLE image, SYSTEM_TABLE *table)
{
    BOOT_SERVICES *bs;
    EFI_HANDLE *handles = 0;
    UINTN count = 0, i, ports_count = 0, spoken, bytes;
    AUDIO_IO *audio = 0;
    AUDIO_PORT *ports = 0;
    EFI_STATUS status;
    void *arena = 0;

    st = table;
    bs = st->BootServices;

    status = load_driver(image);
    if (status) { say_value("FAIL load driver, code ", status & 0xFFFF); goto done; }
    say("SPEECH: driver loaded\n");

    /* Ask the firmware to attach drivers to every device. */
    status = bs->LocateHandleBuffer(0 /* AllHandles */, 0, 0, &count, &handles);
    if (status) { say_value("FAIL list devices, code ", status & 0xFFFF); goto done; }
    for (i = 0; i < count; i++) bs->ConnectController(handles[i], 0, 0, 1);
    bs->FreePool(handles);

    status = bs->LocateHandleBuffer(2 /* ByProtocol */, &audio_guid, 0, &count,
                                    &handles);
    if (status) { say_value("FAIL no audio device, code ", status & 0xFFFF); goto done; }
    status = bs->HandleProtocol(handles[0], &audio_guid, (void **)&audio);
    bs->FreePool(handles);
    if (status) { say_value("FAIL open audio, code ", status & 0xFFFF); goto done; }
    if (audio->Revision != AUDIO_REVISION) {
        say_value("FAIL unexpected interface revision ", audio->Revision);
        goto done;
    }
    status = audio->GetOutputs(audio, &ports, &ports_count);
    if (status || !ports_count) { say("FAIL no outputs\n"); goto done; }

    status = audio->SetupPlayback(audio, 1 /* first output */, GAIN_DB,
                                  FREQ_48K, BITS_16, 2, 0);
    if (status) { say_value("FAIL setup, code ", status & 0xFFFF); goto done; }

    if (bs->AllocatePool(2 /* EfiLoaderData */, ARENA_BYTES, &arena)) {
        say("FAIL no memory\n");
        goto done;
    }
    /* Pico relies on zeroed memory, which AllocatePool does not provide.
     * With leftover bytes it still "succeeds" but produces different speech. */
    memset(arena, 0, ARENA_BYTES);
    spoken = synthesize(PHRASE, arena);
    if (!spoken) goto done;
    say_value("SPEECH: samples ", spoken);
    dump_speech(spoken);
    bytes = to_48k_stereo(spoken + TAIL_16K); /* the tail is still zero */
    status = audio->StartPlayback(audio, samples, bytes, 0);
    if (status) { say_value("FAIL playback, code ", status & 0xFFFF); goto done; }
    say("SPEECH: playback finished\n");

done:
    say("SPEECH: done\n");
    bs->Stall(3000000);
    return 0;
}
