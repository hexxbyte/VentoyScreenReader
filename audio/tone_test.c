/* UEFI test: load \AudioDxe.efi, then play two beeps (440 Hz, 880 Hz) on the
 * first audio output. Interface layout follows OpenCorePkg 1.0.8 AudioIo.h.
 * Progress goes to the screen and to I/O port 0xE9 (QEMU debug console). */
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

/* 0.5 s tone, 0.25 s silence, 0.5 s tone; 48 kHz stereo. */
#define FRAMES 60000
static short samples[FRAMES * 2];
static SYSTEM_TABLE *st;

static void say(const char *s)
{
    CHAR16 wide[2] = {0, 0};
    for (; *s; s++) {
        __asm__ volatile("outb %0, $0xE9" : : "a"((UINT8)*s));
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

static void beep(int first_frame, int count, int hz)
{
    int i;
    for (i = 0; i < count; i++) {
        /* Triangle wave: no math library needed, softer than a square. */
        int phase = (int)(((long long)i * hz * 32000 / 48000) % 32000);
        int v = phase < 16000 ? phase - 8000 : 24000 - phase;
        samples[(first_frame + i) * 2] = samples[(first_frame + i) * 2 + 1] =
            (short)v;
    }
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
    UINTN count = 0, i, ports_count = 0;
    AUDIO_IO *audio = 0;
    AUDIO_PORT *ports = 0;
    EFI_STATUS status;

    st = table;
    bs = st->BootServices;

    status = load_driver(image);
    if (status) { say_value("FAIL load driver, code ", status & 0xFFFF); goto done; }
    say("TONE: driver loaded\n");

    /* Ask the firmware to attach drivers to every device. */
    status = bs->LocateHandleBuffer(0 /* AllHandles */, 0, 0, &count, &handles);
    if (status) { say_value("FAIL list devices, code ", status & 0xFFFF); goto done; }
    for (i = 0; i < count; i++) bs->ConnectController(handles[i], 0, 0, 1);
    bs->FreePool(handles);

    status = bs->LocateHandleBuffer(2 /* ByProtocol */, &audio_guid, 0, &count,
                                    &handles);
    if (status) { say_value("FAIL no audio device, code ", status & 0xFFFF); goto done; }
    say_value("TONE: audio devices ", count);
    status = bs->HandleProtocol(handles[0], &audio_guid, (void **)&audio);
    bs->FreePool(handles);
    if (status) { say_value("FAIL open audio, code ", status & 0xFFFF); goto done; }
    if (audio->Revision != AUDIO_REVISION) {
        say_value("FAIL unexpected interface revision ", audio->Revision);
        goto done;
    }
    status = audio->GetOutputs(audio, &ports, &ports_count);
    if (status || !ports_count) { say("FAIL no outputs\n"); goto done; }
    say_value("TONE: outputs ", ports_count);

    status = audio->SetupPlayback(audio, 1 /* first output */, GAIN_DB,
                                  FREQ_48K, BITS_16, 2, 0);
    if (status) { say_value("FAIL setup, code ", status & 0xFFFF); goto done; }

    beep(0, 24000, 440);
    beep(36000, 24000, 880);
    status = audio->StartPlayback(audio, samples, sizeof(samples), 0);
    if (status) { say_value("FAIL playback, code ", status & 0xFFFF); goto done; }
    say("TONE: playback finished\n");

done:
    say("TONE: done\n");
    bs->Stall(3000000);
    return 0;
}
