/* UEFI menu-highlight logger.
 * Hooks the firmware text console, then starts the original boot loader
 * from \EFI\BOOT\BOOTORIG.EFI on the same volume.
 * Log lines go to I/O port 0xE9 (QEMU: -debugcon file:menu.log).
 * For virtual machine testing; x86-64 only. */
#include "highlight.h"

typedef unsigned long long UINTN;
typedef UINTN EFI_STATUS;
typedef void *EFI_HANDLE;
typedef unsigned short CHAR16;
typedef unsigned char UINT8;

#define EFI_ERR(n) (0x8000000000000000ULL | (n))

typedef struct { unsigned long a; unsigned short b, c; UINT8 d[8]; } EFI_GUID;
typedef struct { UINT8 type, subtype, length[2]; } DEVICE_PATH;

typedef struct TEXT_OUT TEXT_OUT;
struct TEXT_OUT {
    void *Reset;
    EFI_STATUS (*OutputString)(TEXT_OUT *, CHAR16 *);
    void *TestString, *QueryMode, *SetMode;
    EFI_STATUS (*SetAttribute)(TEXT_OUT *, UINTN);
    EFI_STATUS (*ClearScreen)(TEXT_OUT *);
    EFI_STATUS (*SetCursorPosition)(TEXT_OUT *, UINTN, UINTN);
    void *EnableCursor, *Mode;
};

typedef struct {
    char Hdr[24];
    void *before_handle_protocol[16];
    EFI_STATUS (*HandleProtocol)(EFI_HANDLE, EFI_GUID *, void **);
    void *before_load_image[5];
    EFI_STATUS (*LoadImage)(UINT8, EFI_HANDLE, DEVICE_PATH *, void *, UINTN,
                            EFI_HANDLE *);
    EFI_STATUS (*StartImage)(EFI_HANDLE, UINTN *, CHAR16 **);
    void *before_stall[4];
    EFI_STATUS (*Stall)(UINTN);
} BOOT_SERVICES;

typedef struct {
    char Hdr[24];
    CHAR16 *FirmwareVendor;
    unsigned int FirmwareRevision;
    EFI_HANDLE ConsoleInHandle;
    void *ConIn;
    EFI_HANDLE ConsoleOutHandle;
    TEXT_OUT *ConOut;
    EFI_HANDLE StandardErrorHandle;
    void *StdErr, *RuntimeServices;
    BOOT_SERVICES *BootServices;
} SYSTEM_TABLE;

typedef struct {
    unsigned int Revision;
    EFI_HANDLE ParentHandle;
    SYSTEM_TABLE *SystemTable;
    EFI_HANDLE DeviceHandle;
} LOADED_IMAGE;

static EFI_GUID loaded_image_guid =
    {0x5B1B31A1, 0x9562, 0x11d2, {0x8E,0x3F,0x00,0xA0,0xC9,0x69,0x72,0x3B}};
static EFI_GUID device_path_guid =
    {0x09576e91, 0x6d3f, 0x11d2, {0x8E,0x39,0x00,0xA0,0xC9,0x69,0x72,0x3B}};

#define NEXT_PATH L"\\EFI\\BOOT\\BOOTORIG.EFI"

static TEXT_OUT *con;
static TEXT_OUT original;
static hl_state hl;

static void log_byte(UINT8 c)
{
    __asm__ volatile("outb %0, $0xE9" : : "a"(c));
}

static void log_ascii(const char *s)
{
    while (*s) log_byte((UINT8)*s++);
}

static void log_number(UINTN v)
{
    char buf[24];
    int i = 23;
    buf[i] = 0;
    do { buf[--i] = (char)('0' + v % 10); v /= 10; } while (v);
    log_ascii(buf + i);
}

static void log_utf8(const hl_char *s)
{
    for (; *s; s++) {
        unsigned c = *s;
        if (c < 0x80) {
            log_byte((UINT8)c);
        } else if (c < 0x800) {
            log_byte((UINT8)(0xC0 | (c >> 6)));
            log_byte((UINT8)(0x80 | (c & 63)));
        } else {
            log_byte((UINT8)(0xE0 | (c >> 12)));
            log_byte((UINT8)(0x80 | ((c >> 6) & 63)));
            log_byte((UINT8)(0x80 | (c & 63)));
        }
    }
}

static void on_highlight(size_t row, size_t attr, const hl_char *text)
{
    log_ascii("HIGHLIGHT row=");
    log_number(row);
    log_ascii(" attr=");
    log_number(attr);
    log_ascii(" text=");
    log_utf8(text);
    log_ascii("\n");
}

static EFI_STATUS hook_output(TEXT_OUT *self, CHAR16 *s)
{
    if (self == con) hl_output(&hl, s);
    return original.OutputString(self, s);
}

static EFI_STATUS hook_attribute(TEXT_OUT *self, UINTN attr)
{
    if (self == con) hl_set_attr(&hl, attr);
    return original.SetAttribute(self, attr);
}

static EFI_STATUS hook_clear(TEXT_OUT *self)
{
    if (self == con) hl_clear(&hl);
    return original.ClearScreen(self);
}

static EFI_STATUS hook_cursor(TEXT_OUT *self, UINTN column, UINTN row)
{
    if (self == con) hl_set_row(&hl, row);
    return original.SetCursorPosition(self, column, row);
}

/* Build "device path of our volume" + "file path of the next loader". */
static DEVICE_PATH *next_loader_path(const DEVICE_PATH *device)
{
    static UINT8 buf[1024];
    const UINT8 *p = (const UINT8 *)device;
    UINTN used = 0, i, name_bytes = sizeof(NEXT_PATH);
    while (!(p[0] == 0x7F && p[1] == 0xFF)) {
        UINTN len = p[2] | ((UINTN)p[3] << 8);
        if (len < 4 || used + len + name_bytes + 8 > sizeof(buf)) return 0;
        for (i = 0; i < len; i++) buf[used++] = p[i];
        p += len;
    }
    buf[used++] = 4;                       /* media device path */
    buf[used++] = 4;                       /* file path node */
    buf[used++] = (UINT8)(name_bytes + 4);
    buf[used++] = 0;
    for (i = 0; i < name_bytes; i++) buf[used++] = ((const UINT8 *)NEXT_PATH)[i];
    buf[used++] = 0x7F;                    /* end of device path */
    buf[used++] = 0xFF;
    buf[used++] = 4;
    buf[used++] = 0;
    return (DEVICE_PATH *)buf;
}

static EFI_STATUS fail(SYSTEM_TABLE *st, CHAR16 *message, EFI_STATUS status)
{
    log_ascii("ERROR: could not start BOOTORIG.EFI\n");
    st->ConOut->OutputString(st->ConOut, message);
    st->BootServices->Stall(10000000);
    return status;
}

EFI_STATUS efi_main(EFI_HANDLE image, SYSTEM_TABLE *st)
{
    BOOT_SERVICES *bs = st->BootServices;
    LOADED_IMAGE *loaded = 0;
    DEVICE_PATH *device = 0, *path;
    EFI_HANDLE next = 0;
    EFI_STATUS status;

    status = bs->HandleProtocol(image, &loaded_image_guid, (void **)&loaded);
    if (status) return fail(st, L"Logger: no image information\r\n", status);
    status = bs->HandleProtocol(loaded->DeviceHandle, &device_path_guid,
                                (void **)&device);
    if (status) return fail(st, L"Logger: no device path\r\n", status);
    path = next_loader_path(device);
    if (!path) return fail(st, L"Logger: bad device path\r\n", EFI_ERR(2));
    status = bs->LoadImage(0, image, path, 0, 0, &next);
    if (status)
        return fail(st, L"Logger: cannot load BOOTORIG.EFI\r\n", status);

    con = st->ConOut;
    original = *con;
    hl.emit = on_highlight;
    con->OutputString = hook_output;
    con->SetAttribute = hook_attribute;
    con->ClearScreen = hook_clear;
    con->SetCursorPosition = hook_cursor;
    log_ascii("LOGGER: hooks installed\n");

    /* We stay in memory while the next loader runs. */
    status = bs->StartImage(next, 0, 0);

    hl_flush(&hl);
    con->OutputString = original.OutputString;
    con->SetAttribute = original.SetAttribute;
    con->ClearScreen = original.ClearScreen;
    con->SetCursorPosition = original.SetCursorPosition;
    log_ascii("LOGGER: next loader returned, status code ");
    log_number(status & 0xFFFF);
    log_ascii("\n");
    return status;
}
