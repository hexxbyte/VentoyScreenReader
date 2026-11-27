/* Ventoy boot screen reader (x86-64 UEFI).
 *
 * Installed as \EFI\BOOT\BOOTX64.EFI. It loads \EFI\BOOT\AUDIODXE.EFI and
 * SVOX Pico, asks which sound output to use, watches the text console for
 * highlighted lines, and starts the original loader, renamed to
 * \EFI\BOOT\BOOTORIG.EFI.
 *
 * The console hooks only note what to say. A periodic timer generates speech
 * in short slices and plays it in the background. A new highlight cancels
 * both. If speech cannot start, Ventoy is started anyway.
 *
 * Keys: Control stops speech. '-' is quieter and '=' is louder. '9' is slower
 * and '0' is faster.
 *
 * Builds with -DREADER_DEBUG log progress to I/O port 0xE9 (QEMU debug
 * console). Release builds do not touch that port. */
#include <string.h>
#include "picoapi.h"
#include "highlight.h"
#include "speakable.h"
#include "message.h"
#include "controls.h"

/* The installer looks for this text to recognise an installed reader. */
__attribute__((used)) static const char reader_marker[] =
    "VENTOY-SCREEN-READER-STUB";

typedef unsigned long long UINTN;
typedef UINTN EFI_STATUS;
typedef void *EFI_HANDLE;
typedef void *EFI_EVENT;
typedef unsigned short CHAR16;
typedef unsigned char UINT8;
typedef struct { unsigned int a; unsigned short b, c; UINT8 d[8]; } EFI_GUID;

typedef struct TEXT_OUT TEXT_OUT;
struct TEXT_OUT {
    void *Reset;
    EFI_STATUS (*OutputString)(TEXT_OUT *, CHAR16 *);
    void *TestString, *QueryMode, *SetMode;
    EFI_STATUS (*SetAttribute)(TEXT_OUT *, UINTN);
    EFI_STATUS (*ClearScreen)(TEXT_OUT *);
    EFI_STATUS (*SetCursorPosition)(TEXT_OUT *, UINTN, UINTN);
};

typedef void (*EVENT_NOTIFY)(EFI_EVENT, void *);

typedef struct {
    char Hdr[24];
    UINTN (*RaiseTPL)(UINTN);
    void (*RestoreTPL)(UINTN);
    void *s2[3];
    EFI_STATUS (*AllocatePool)(int, UINTN, void **);
    EFI_STATUS (*FreePool)(void *);
    EFI_STATUS (*CreateEvent)(unsigned int, UINTN, EVENT_NOTIFY, void *,
                              EFI_EVENT *);
    EFI_STATUS (*SetTimer)(EFI_EVENT, int, UINTN);
    void *s9[2];
    EFI_STATUS (*CloseEvent)(EFI_EVENT);
    void *s12[4];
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

_Static_assert(__builtin_offsetof(BOOT_SERVICES, CreateEvent) == 24 + 7 * 8, "");
_Static_assert(__builtin_offsetof(BOOT_SERVICES, CloseEvent) == 24 + 11 * 8, "");
_Static_assert(__builtin_offsetof(BOOT_SERVICES, HandleProtocol) == 24 + 16 * 8, "");
_Static_assert(__builtin_offsetof(BOOT_SERVICES, LoadImage) == 24 + 22 * 8, "");
_Static_assert(__builtin_offsetof(BOOT_SERVICES, Stall) == 24 + 28 * 8, "");
_Static_assert(__builtin_offsetof(BOOT_SERVICES, LocateHandleBuffer) == 24 + 36 * 8, "");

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
typedef void (*AUDIO_DONE)(AUDIO_IO *, void *);
struct AUDIO_IO {
    UINTN Revision;
    EFI_STATUS (*GetOutputs)(AUDIO_IO *, AUDIO_PORT **, UINTN *);
    void *RawGainToDecibels;
    EFI_STATUS (*SetupPlayback)(AUDIO_IO *, UINTN mask, signed char gain,
                                int freq, int bits, UINT8 channels,
                                UINTN delay_ms);
    void *StartPlayback;
    EFI_STATUS (*StartPlaybackAsync)(AUDIO_IO *, void *, UINTN, UINTN,
                                     AUDIO_DONE, void *);
    EFI_STATUS (*StopPlayback)(AUDIO_IO *);
};

typedef struct {
    unsigned short scan;
    CHAR16 ch;
} INPUT_KEY;

typedef struct {
    INPUT_KEY key;
    unsigned int shift;
    UINT8 toggle;
} KEY_DATA;

typedef struct SIMPLE_IN SIMPLE_IN;
struct SIMPLE_IN {
    void *Reset;
    EFI_STATUS (*ReadKeyStroke)(SIMPLE_IN *, INPUT_KEY *);
    void *WaitForKey;
};

typedef struct INPUT_EX INPUT_EX;
struct INPUT_EX {
    void *Reset;
    EFI_STATUS (*ReadKeyStrokeEx)(INPUT_EX *, KEY_DATA *);
    void *WaitForKeyEx;
    EFI_STATUS (*SetState)(INPUT_EX *, UINT8 *);
};

#define EFI_NOT_READY 0x8000000000000006ULL

#define AUDIO_REVISION 4
#define FREQ_48K (1 << 6)
#define BITS_16 (1 << 1)
#define GAIN_DB 0 /* the volume keys scale the samples instead */

/* Output choice: each is announced, then there is this long to press Enter.
 * Each is offered once; if none is chosen the reader picks one itself, so
 * booting never hangs. */
#define CHOICE_WAIT_MS 5000
#define MAX_OUTPUTS 32
#define DEVICE_SPEAKER 1

#define TPL_CALLBACK 8
#define EVT_TIMER_SIGNAL 0x80000200u
#define EVT_EXIT_BOOT_SERVICES 0x00000201u
#define TIMER_PERIODIC 1
#define TICK_100NS 100000 /* 10 ms */
#define SLICE_MS 5        /* speech generation time allowed per tick */

static EFI_GUID loaded_image_guid =
    {0x5B1B31A1, 0x9562, 0x11d2, {0x8E,0x3F,0x00,0xA0,0xC9,0x69,0x72,0x3B}};
static EFI_GUID device_path_guid =
    {0x09576e91, 0x6d3f, 0x11d2, {0x8E,0x39,0x00,0xA0,0xC9,0x69,0x72,0x3B}};
static EFI_GUID audio_guid =
    {0x22266891, 0x2032, 0x4BAE, {0xB7,0xB5,0x43,0x74,0xE7,0x32,0x09,0x49}};
static EFI_GUID input_ex_guid =
    {0xdd9e7534, 0x7762, 0x4698, {0x8c,0x14,0xf5,0x85,0x17,0xa6,0x25,0xaa}};

#define DRIVER_PATH L"\\EFI\\BOOT\\AUDIODXE.EFI"
#define NEXT_PATH L"\\EFI\\BOOT\\BOOTORIG.EFI"
/* Only text mode can be read. ventoy.json should select it; if no menu text
 * has appeared by now, say how to switch by hand. */
#define HINT "If the menu stays silent, press F 7 for text mode."
#define HINT_AFTER_MS 20000

#define ARENA_BYTES 2500000
/* The longest screen, Help, takes about 71 s at normal speed and longer when
 * slowed down. */
#define MAX_SPEECH (16000 * 130)
#define TAIL_16K 1600
#define TEXT_BYTES MSG_BYTES
#define RATE_TAG_BYTES 32
/* A screen with no highlighted line is read once its text stops changing. */
#define QUIET_MS 800
/* Silence after each phrase, a little more than AudioDxe's 512 KB ring. */
#define GUARD_BYTES (512 * 1024 + 4096)
#define FREQ_44K (1 << 5)

static SYSTEM_TABLE *st;
static BOOT_SERVICES *bs;
static TEXT_OUT *con, original;
static hl_state hl;
static AUDIO_IO *audio;
static pico_Engine engine;
static short speech[MAX_SPEECH + TAIL_16K];
static short samples[(MAX_SPEECH + TAIL_16K) * 6 + GUARD_BYTES / 2];

/* Shared between the console hooks and the timer. The hooks raise the task
 * priority to TPL_CALLBACK while changing these, which holds off the timer. */
static char wanted[TEXT_BYTES];
static int pending, generating;
static volatile int playing, stopped;
static UINTN text_left, text_sent, spoken, asked_at, ticks_per_ms;
static UINTN play_started, play_ms, play_bytes;
static CHAR16 last_text[HL_MAX + 1];
static size_t last_row = (size_t)-1;
static UINTN ready_at;
static msg_state plain;       /* plain text since the screen was cleared */
static int selection_shown;   /* a highlighted line is on this screen */
static UINTN last_plain_at;
static int menu_heard, hint_given;
static int menu_started;   /* Ventoy has been given control */
static unsigned long long output_mask = 1;
static struct { AUDIO_IO *io; UINTN port; int device; } outputs[MAX_OUTPUTS];
static UINTN output_count;
static int volume = VOLUME_DEFAULT;
static int speech_rate = RATE_DEFAULT;
static int rate_changed; /* a speed key has been used */
/* What Pico is given: 'wanted', with the speed in front once that matters. */
static char fed[RATE_TAG_BYTES + TEXT_BYTES];
static SIMPLE_IN *simple_in;
static INPUT_EX *input_ex;
static EFI_STATUS (*original_read)(SIMPLE_IN *, INPUT_KEY *);
static EFI_STATUS (*original_read_ex)(INPUT_EX *, KEY_DATA *);
static EFI_STATUS (*original_set_state)(INPUT_EX *, UINT8 *);

static void debug_byte(char c)
{
#ifdef READER_DEBUG
    __asm__ volatile("outb %0, $0xE9" : : "a"((UINT8)c));
#else
    (void)c;
#endif
}

static void log_text(const char *s)
{
    while (*s) debug_byte(*s++);
}

static void log_number(UINTN v)
{
    char buf[24];
    int i = 23;
    buf[i] = 0;
    do { buf[--i] = (char)('0' + v % 10); v /= 10; } while (v);
    log_text(buf + i);
}

static void log_line(const char *label, UINTN v)
{
    log_text(label);
    log_number(v);
    log_text("\n");
}

static UINTN cycles(void)
{
    unsigned int low, high;
    __asm__ volatile("rdtsc" : "=a"(low), "=d"(high));
    return ((UINTN)high << 32) | low;
}

/* Stop sound and speech generation. Call at TPL_CALLBACK. */
static void silence(void)
{
    if (playing) {
        audio->StopPlayback(audio);
        playing = 0;
        log_line("READER: interrupted playback, after ms=",
                 (cycles() - play_started) / ticks_per_ms);
    }
    if (generating) {
        pico_resetEngine(engine, PICO_RESET_SOFT);
        generating = 0;
        log_text("READER: cancelled generation\n");
    }
    pending = 0;
}

static void request(const char *text)
{
    size_t i;
    for (i = 0; i + 1 < TEXT_BYTES && text[i]; i++) wanted[i] = text[i];
    wanted[i] = 0;
    pending = 1;
    asked_at = cycles();
}

static void append(char *to, UINTN room, const char *from)
{
    UINTN n = strlen(to);
    while (*from && n + 1 < room) to[n++] = *from++;
    to[n] = 0;
}

static void append_number(char *to, UINTN room, UINTN v)
{
    char digits[24];
    int i = 23;
    digits[i] = 0;
    do { digits[--i] = (char)('0' + v % 10); v /= 10; } while (v);
    append(to, room, digits + i);
}

/* Pico keeps a speed until it is given another, so after the first speed key
 * every phrase says which to use, normal speed included. The tag is left open
 * on purpose: closing it adds a pause and slows the end of the phrase. Menu
 * text cannot add tags, because '<' is removed from it. */
static void prepare_text(void)
{
    fed[0] = 0;
    if (rate_changed) {
        append(fed, sizeof(fed), "<speed level=\"");
        append_number(fed, sizeof(fed), (UINTN)rate_percent[speech_rate]);
        append(fed, sizeof(fed), "\">");
    }
    append(fed, sizeof(fed), wanted);
}

static void on_highlight(size_t row, size_t attr, const hl_char *text)
{
    char clean[TEXT_BYTES];
    size_t i;
    UINTN old;
    (void)attr;
    if (stopped) return;
    selection_shown = 1;
    msg_reset(&plain);
    /* The menu may redraw an unchanged selection; don't restart its name. */
    for (i = 0; text[i] && text[i] == last_text[i]; i++) {}
    if (row == last_row && text[i] == last_text[i]) return;
    for (i = 0; i < HL_MAX && text[i]; i++) last_text[i] = text[i];
    last_text[i] = 0;
    last_row = row;
    if (!speakable(text, clean, sizeof(clean))) return;

    old = bs->RaiseTPL(TPL_CALLBACK);
    menu_heard = 1;
    silence();
    request(clean);
    log_text("READER: highlight ");
    log_text(clean);
    log_text("\n");
    bs->RestoreTPL(old);
}

/* Workarounds for AudioDxe 1.0.8, which keeps stream positions between
 * sounds:
 * 1. New audio is placed in its 512 KB ring at the last position seen. Setting
 *    up a different format and then ours makes it reset the stream and clear
 *    that position.
 * 2. Its "finished" check still compares against the previous sound's last
 *    position, so its first check can count up to one ring too much. The
 *    silence after each phrase is longer than that, so only silence is lost.
 * "Finished" can therefore arrive anywhere in the trailing silence. */
static void playback_done(AUDIO_IO *io, void *context)
{
    UINTN took = (cycles() - play_started) / ticks_per_ms;
    (void)io; (void)context;
    playing = 0;
    log_text("READER: playback ended, took ms=");
    log_number(took);
    log_line(" speech ms=", play_ms);
}

static void start_playback(void)
{
    UINTN before = cycles();
    EFI_STATUS status;
    status = audio->SetupPlayback(audio, output_mask, GAIN_DB, FREQ_44K,
                                  BITS_16, 2, 0);
    if (!status)
        status = audio->SetupPlayback(audio, output_mask, GAIN_DB, FREQ_48K,
                                      BITS_16, 2, 0);
    if (status) { log_line("READER: audio setup failed ", status & 0xFFFF); return; }
    log_line("READER: stream reset ms=", (cycles() - before) / ticks_per_ms);
    playing = 1;
    play_started = cycles();
    status = audio->StartPlaybackAsync(audio, samples, play_bytes, 0,
                                       playback_done, 0);
    if (status) {
        playing = 0;
        log_line("READER: playback failed ", status & 0xFFFF);
        return;
    }
    log_text("READER: playback started\n");
}

static void play(void)
{
    UINTN i, k, out = 0, hash = 2166136261u;

    for (i = 0; i < spoken; i++)
        hash = ((hash ^ (unsigned short)speech[i]) * 16777619u) & 0xFFFFFFFFu;
    log_text("READER: generated samples=");
    log_number(spoken);
    log_text(" hash=");
    log_number(hash);
    log_text(" text=");
    log_text(wanted);
    log_text("\n");

    for (i = spoken; i < spoken + TAIL_16K; i++) speech[i] = 0;
    for (i = 0; i < spoken + TAIL_16K; i++) {
        int a = speech[i];
        int b = i + 1 < spoken + TAIL_16K ? speech[i + 1] : 0;
        for (k = 0; k < 3; k++) {
            short v = (short)((a + (b - a) * (int)k / 3) *
                              volume_scale[volume] / 32768);
            samples[out++] = v;
            samples[out++] = v;
        }
    }
    play_ms = (spoken + TAIL_16K) / 16;
    for (i = 0; i < GUARD_BYTES / 2; i++) samples[out++] = 0;
    play_bytes = out * sizeof(short);
    log_line("READER: ms from request to audio ready=",
             (cycles() - asked_at) / ticks_per_ms);
    start_playback();
}

static void tick(EFI_EVENT event, void *context)
{
    UINTN start = cycles();
    (void)event; (void)context;
    if (stopped) return;
    if (menu_started && !menu_heard && !hint_given && !pending &&
        !generating && !playing &&
        cycles() - ready_at > HINT_AFTER_MS * ticks_per_ms) {
        hint_given = 1;
        asked_at = cycles();
        request(HINT);
        log_text("READER: no menu text yet; giving the F7 hint\n");
        start = cycles();
    }
    if (plain.len && cycles() - last_plain_at > QUIET_MS * ticks_per_ms) {
        /* Ventoy's help is drawn without clearing the screen, so it is
         * recognised by its closing prompt. */
        if ((!selection_shown || strstr(plain.text, "ress ESC to return")) &&
            msg_worth_reading(&plain)) {
            menu_heard = 1;
            silence();
            request(plain.text);
            log_text("READER: message ");
            log_text(plain.text);
            log_text("\n");
            last_row = (size_t)-1; /* speak the next selection again */
            start = cycles();
        }
        msg_reset(&plain);
    }
    if (pending) {
        pending = 0;
        generating = 1;
        spoken = 0;
        text_sent = 0;
        prepare_text();
        for (text_left = 1; fed[text_left - 1]; text_left++) {}
    }
    while (generating && cycles() - start < SLICE_MS * ticks_per_ms) {
        short chunk[256];
        pico_Int16 got = 0, sent = 0, type;
        pico_Status status;
        int n;
        if (text_left) {
            if (pico_putTextUtf8(engine, (const pico_Char *)fed + text_sent,
                                 (pico_Int16)text_left, &sent)) goto broken;
            text_sent += (UINTN)sent;
            text_left -= (UINTN)sent;
        }
        status = pico_getData(engine, chunk, sizeof(chunk), &got, &type);
        if (status != PICO_STEP_BUSY && status != PICO_STEP_IDLE) goto broken;
        for (n = 0; n < got / 2 && spoken < MAX_SPEECH; n++)
            speech[spoken++] = chunk[n];
        if (status == PICO_STEP_IDLE && !text_left) {
            generating = 0;
            if (spoken) play();
        }
    }
    return;
broken:
    generating = 0;
    pico_resetEngine(engine, PICO_RESET_FULL);
    log_text("READER: speech generation failed\n");
}

/* An operating system is taking over: sound hardware must not keep reading
 * memory that is about to be reused. No memory may be allocated here. */
static void before_exit_boot_services(EFI_EVENT event, void *context)
{
    (void)event; (void)context;
    stopped = 1;
    log_line("READER: audio stream active at takeover=", (UINTN)playing);
    if (playing) audio->StopPlayback(audio);
    playing = 0;
    log_text("READER: stopped for operating system start\n");
}

static EFI_STATUS hook_output(TEXT_OUT *self, CHAR16 *s)
{
    if (self == con) {
        UINTN old;
        hl_output(&hl, s);
        old = bs->RaiseTPL(TPL_CALLBACK);
        if (!(hl.attr & 0x70)) {
            const CHAR16 *p;
            for (p = s; *p; p++) msg_add(&plain, *p);
            last_plain_at = cycles();
        }
        bs->RestoreTPL(old);
    }
    return original.OutputString(self, s);
}

static EFI_STATUS hook_attribute(TEXT_OUT *self, UINTN attr)
{
    if (self == con) hl_set_attr(&hl, attr);
    return original.SetAttribute(self, attr);
}

static EFI_STATUS hook_clear(TEXT_OUT *self)
{
    if (self == con) {
        UINTN old;
        hl_clear(&hl);
        old = bs->RaiseTPL(TPL_CALLBACK);
        msg_reset(&plain);
        selection_shown = 0;
        bs->RestoreTPL(old);
        last_row = (size_t)-1; /* a new screen: speak its selection again */
    }
    return original.ClearScreen(self);
}

static EFI_STATUS hook_cursor(TEXT_OUT *self, UINTN column, UINTN row)
{
    if (self == con) {
        UINTN old;
        hl_set_row(&hl, row);
        old = bs->RaiseTPL(TPL_CALLBACK);
        msg_break(&plain); /* text placed elsewhere is a new line */
        bs->RestoreTPL(old);
    }
    return original.SetCursorPosition(self, column, row);
}

/* Say something because of a key press. */
static void say_now(const char *text)
{
    UINTN old = bs->RaiseTPL(TPL_CALLBACK);
    silence();
    request(text);
    log_text("READER: announce ");
    log_text(text);
    log_text("\n");
    bs->RestoreTPL(old);
}

static void change_volume(int step)
{
    static char text[] = "Volume 10.";
    int level = volume + step, n = 7;
    if (level < VOLUME_MIN) level = VOLUME_MIN;
    if (level > VOLUME_MAX) level = VOLUME_MAX;
    volume = level;
    if (level >= 10) text[n++] = '1';
    text[n++] = (char)('0' + level % 10);
    text[n++] = '.';
    text[n] = 0;
    log_line("READER: volume ", (UINTN)volume);
    say_now(text);
}

static void change_rate(int step)
{
    char text[16];
    int level = speech_rate + step;
    if (level < RATE_MIN) level = RATE_MIN;
    if (level > RATE_MAX) level = RATE_MAX;
    speech_rate = level;
    rate_changed = 1;
    text[0] = 0;
    append(text, sizeof(text), "Speed ");
    append_number(text, sizeof(text), (UINTN)level);
    append(text, sizeof(text), ".");
    log_line("READER: speed ", (UINTN)level);
    say_now(text);
}

static void stop_speaking(void)
{
    UINTN old = bs->RaiseTPL(TPL_CALLBACK);
    silence();
    msg_reset(&plain); /* don't start reading this screen afterwards */
    log_text("READER: stop key\n");
    bs->RestoreTPL(old);
}

/* Handle the reader's own keys. Returns 1 if the menu may see the key. */
static int reader_key(const KEY_DATA *data)
{
    switch (classify_key(data->key.scan, data->key.ch, data->shift)) {
    case KEY_PASS: return 1;
    case KEY_STOP: stop_speaking(); return 0;
    case KEY_VOLUME_UP: change_volume(1); return 0;
    case KEY_VOLUME_DOWN: change_volume(-1); return 0;
    case KEY_FASTER: change_rate(1); return 0;
    case KEY_SLOWER: change_rate(-1); return 0;
    default: return 0;
    }
}

static EFI_STATUS hook_read_ex(INPUT_EX *self, KEY_DATA *data)
{
    EFI_STATUS status = original_read_ex(self, data);
    if (status || self != input_ex || stopped) return status;
    return reader_key(data) ? status : EFI_NOT_READY;
}

/* The older keyboard interface has no modifier information, but the volume
 * keys still work through it. */
static EFI_STATUS hook_read(SIMPLE_IN *self, INPUT_KEY *key)
{
    EFI_STATUS status = original_read(self, key);
    KEY_DATA data;
    if (status || self != simple_in || stopped || (!key->scan && !key->ch))
        return status;
    data.key = *key;
    data.shift = 0;
    data.toggle = 0;
    return reader_key(&data) ? status : EFI_NOT_READY;
}

static EFI_STATUS hook_set_state(INPUT_EX *self, UINT8 *toggle)
{
    UINT8 wanted_state = (UINT8)(*toggle | TOGGLE_VALID | TOGGLE_EXPOSE);
    return original_set_state(self, &wanted_state);
}

static void start_keyboard(void)
{
    UINT8 state = TOGGLE_VALID | TOGGLE_EXPOSE;
    EFI_STATUS status;
    simple_in = st->con_in;
    if (bs->HandleProtocol(st->in_handle, &input_ex_guid, (void **)&input_ex)) {
        input_ex = 0;
        log_text("READER: keyboard has no extended input; no reader keys\n");
        return;
    }
    original_read_ex = input_ex->ReadKeyStrokeEx;
    original_set_state = input_ex->SetState;
    status = original_set_state(input_ex, &state);
    log_line("READER: asked for modifier keys, status code ", status & 0xFFFF);
}

static void hook_keyboard(void)
{
    if (simple_in) {
        original_read = simple_in->ReadKeyStroke;
        simple_in->ReadKeyStroke = hook_read;
    }
    if (!input_ex) return;
    input_ex->ReadKeyStrokeEx = hook_read_ex;
    input_ex->SetState = hook_set_state;
}

static void unhook_keyboard(void)
{
    if (simple_in) simple_in->ReadKeyStroke = original_read;
    if (!input_ex) return;
    input_ex->ReadKeyStrokeEx = original_read_ex;
    input_ex->SetState = original_set_state;
}

/* The next key press, using whichever keyboard interface exists. */
static int next_key(KEY_DATA *data)
{
    data->shift = 0;
    data->toggle = 0;
    if (input_ex) return !original_read_ex(input_ex, data);
    return !st->con_in ||
           ((SIMPLE_IN *)st->con_in)->ReadKeyStroke(st->con_in, &data->key)
               ? 0 : 1;
}

static void use_output(UINTN index)
{
    audio = outputs[index].io;
    output_mask = 1ULL << outputs[index].port;
}

static const char *device_name(int device)
{
    static const char *names[] = {"line out", "speaker", "headphones",
                                  "digital output", "microphone",
                                  "H D M I", "other output"};
    return device >= 0 && device < 7 ? names[device] : "unknown output";
}

/* Has everything asked for been spoken (or stopped)? Playback "finishes" only
 * after its trailing silence, so the speech length is used instead. */
static int speech_over(void)
{
    if (pending || generating) return 0;
    return !playing || (cycles() - play_started) / ticks_per_ms >= play_ms;
}

/* Announces each sound output in turn until Enter is pressed. */
static void choose_output(void)
{
    UINTN index, i, speakers = 0;
    KEY_DATA data;

    /* Speakers first; otherwise keep the order the driver reported. */
    for (i = 0; i < output_count; i++) {
        if (outputs[i].device == DEVICE_SPEAKER) {
            AUDIO_IO *io = outputs[i].io;
            UINTN port = outputs[i].port, j;
            for (j = i; j > speakers; j--) outputs[j] = outputs[j - 1];
            outputs[speakers].io = io;
            outputs[speakers].port = port;
            outputs[speakers].device = DEVICE_SPEAKER;
            speakers++;
        }
    }
    if (output_count == 1) { /* nothing to choose */
        use_output(0);
        log_text("READER: only one sound output; using it\n");
        say_now("Screen reader ready.");
        return;
    }

    st->ConOut->OutputString(st->ConOut,
        L"Screen reader: press Enter when you hear the sound output to use.\r\n");

    for (index = 0; index < output_count; index++) {
        char text[200];
        UINTN quiet_since = 0;
        use_output(index);
        text[0] = 0;
        append(text, sizeof(text), "Sound output ");
        append_number(text, sizeof(text), index + 1);
        append(text, sizeof(text), " of ");
        append_number(text, sizeof(text), output_count);
        append(text, sizeof(text), ", ");
        append(text, sizeof(text), device_name(outputs[index].device));
        append(text, sizeof(text), ". Press Enter to use this one.");
        log_line("READER: offering output ", index + 1);
        say_now(text);

        for (;;) {
            if (next_key(&data)) {
                if (data.key.ch == 13) goto chosen;
                reader_key(&data); /* stop and volume work here too */
                quiet_since = 0;
            }
            if (!speech_over()) {
                quiet_since = 0;
            } else if (!quiet_since) {
                quiet_since = cycles();
            } else if ((cycles() - quiet_since) / ticks_per_ms >=
                       CHOICE_WAIT_MS) {
                break;
            }
            bs->Stall(5000);
        }

        {
            UINTN old = bs->RaiseTPL(TPL_CALLBACK);
            silence();
            bs->RestoreTPL(old);
        }
    }

    use_output(0); /* the first speaker, if there is one */
    log_text("READER: no choice made; using the first output offered\n");
    say_now("No choice made. Starting Ventoy.");
    return;

chosen:
    log_line("READER: chose output ", index + 1);
    say_now("Output selected. Starting Ventoy.");
    /* Don't let a held or repeated Enter reach the boot menu. */
    for (i = 0; i < 100; i++) {
        bs->Stall(5000);
        if (next_key(&data)) {
            if (data.key.ch == 13) i = 0;
            else reader_key(&data);
        }
    }
}

/* Load an image from the volume this program started from. */
static EFI_STATUS load_from_our_volume(EFI_HANDLE image, const CHAR16 *file,
                                       UINTN name_bytes, EFI_HANDLE *result)
{
    static UINT8 path[1024];
    LOADED_IMAGE *loaded = 0;
    UINT8 *device = 0;
    UINTN used = 0, i;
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
    for (i = 0; i < name_bytes; i++) path[used++] = ((const UINT8 *)file)[i];
    path[used++] = 0x7F; path[used++] = 0xFF;
    path[used++] = 4; path[used++] = 0;
    return bs->LoadImage(0, image, path, 0, 0, result);
}

static int start_audio(EFI_HANDLE image)
{
    EFI_HANDLE driver = 0, *handles = 0;
    UINTN count = 0, i, p, ports_count = 0;
    AUDIO_PORT *ports = 0;
    AUDIO_IO *found = 0;

    if (load_from_our_volume(image, DRIVER_PATH, sizeof(DRIVER_PATH), &driver) ||
        bs->StartImage(driver, 0, 0)) return 0;
    if (bs->LocateHandleBuffer(0, 0, 0, &count, &handles)) return 0;
    for (i = 0; i < count; i++) bs->ConnectController(handles[i], 0, 0, 1);
    bs->FreePool(handles);
    if (bs->LocateHandleBuffer(2, &audio_guid, 0, &count, &handles)) return 0;
    /* List every output of every sound card. */
    for (i = 0; i < count; i++) {
        if (bs->HandleProtocol(handles[i], &audio_guid, (void **)&found) ||
            found->Revision != AUDIO_REVISION ||
            found->GetOutputs(found, &ports, &ports_count))
            continue;
        for (p = 0; p < ports_count && p < 64 && output_count < MAX_OUTPUTS;
             p++) {
            outputs[output_count].io = found;
            outputs[output_count].port = p;
            outputs[output_count].device = ports[p].Device;
            output_count++;
            log_text("READER: found output on card ");
            log_number(i + 1);
            log_line(" type ", (UINTN)ports[p].Device);
        }
    }
    bs->FreePool(handles);
    if (!output_count) return 0;
    use_output(0);
    return 1;
}

static int start_pico(void)
{
    static const char voice[] = "PicoVoice";
    static const char *files[2] = {"en-US_ta.bin", "en-US_lh0_sg.bin"};
    static pico_System system;
    pico_Resource resource;
    pico_Retstring name;
    void *arena = 0;
    int i;

    if (bs->AllocatePool(2 /* EfiLoaderData */, ARENA_BYTES, &arena)) return 0;
    /* Pico relies on zeroed memory, which AllocatePool does not provide. */
    memset(arena, 0, ARENA_BYTES);
    if (pico_initialize(arena, ARENA_BYTES, &system) ||
        pico_createVoiceDefinition(system, (const pico_Char *)voice)) return 0;
    for (i = 0; i < 2; i++) {
        if (pico_loadResource(system, (const pico_Char *)files[i], &resource) ||
            pico_getResourceName(system, resource, name) ||
            pico_addResourceToVoiceDefinition(system, (const pico_Char *)voice,
                                              (const pico_Char *)name))
            return 0;
    }
    return !pico_newEngine(system, (const pico_Char *)voice, &engine);
}

EFI_STATUS efi_main(EFI_HANDLE image, SYSTEM_TABLE *table)
{
    EFI_HANDLE next = 0;
    EFI_EVENT timer = 0, takeover = 0;
    EFI_STATUS status;
    UINTN before;
    int speaking = 0;

    st = table;
    bs = st->BootServices;

    before = cycles();
    bs->Stall(20000);
    ticks_per_ms = (cycles() - before) / 20;
    if (!ticks_per_ms) ticks_per_ms = 1;

    /* Load Ventoy first: without it there is nothing to read. */
    status = load_from_our_volume(image, NEXT_PATH, sizeof(NEXT_PATH), &next);
    if (status) {
        log_text("READER: cannot load BOOTORIG.EFI\n");
        st->ConOut->OutputString(st->ConOut,
                                 L"Reader: cannot load BOOTORIG.EFI\r\n");
        bs->Stall(10000000);
        return status;
    }

    if (!start_audio(image)) {
        log_text("READER: no usable audio; starting Ventoy without speech\n");
    } else if (!start_pico()) {
        log_text("READER: Pico failed; starting Ventoy without speech\n");
    } else if (bs->CreateEvent(EVT_EXIT_BOOT_SERVICES, TPL_CALLBACK,
                               before_exit_boot_services, 0, &takeover)) {
        log_text("READER: no shutdown event; starting Ventoy without speech\n");
    } else if (bs->CreateEvent(EVT_TIMER_SIGNAL, TPL_CALLBACK, tick, 0, &timer) ||
               bs->SetTimer(timer, TIMER_PERIODIC, TICK_100NS)) {
        log_text("READER: no timer; starting Ventoy without speech\n");
    } else {
        speaking = 1;
    }

    if (speaking) {
        start_keyboard();
        choose_output();
        con = st->ConOut;
        original = *con;
        hl.emit = on_highlight;
        con->OutputString = hook_output;
        con->SetAttribute = hook_attribute;
        con->ClearScreen = hook_clear;
        con->SetCursorPosition = hook_cursor;
        hook_keyboard();
        ready_at = cycles();
        menu_started = 1;
        log_text("READER: ready\n");
    }

    status = bs->StartImage(next, 0, 0);

    if (speaking) {
        UINTN old = bs->RaiseTPL(TPL_CALLBACK);
        silence();
        stopped = 1;
        bs->RestoreTPL(old);
        con->OutputString = original.OutputString;
        con->SetAttribute = original.SetAttribute;
        con->ClearScreen = original.ClearScreen;
        con->SetCursorPosition = original.SetCursorPosition;
        unhook_keyboard();
    }
    /* Events must not outlive this program's code. */
    if (timer) bs->CloseEvent(timer);
    if (takeover) bs->CloseEvent(takeover);
    log_line("READER: Ventoy returned, status code ", status & 0xFFFF);
    return status;
}
