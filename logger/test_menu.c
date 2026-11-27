/* Fake boot menu for testing the logger under UEFI. It stands in for
 * ventoy_orig.efi: selects each of three entries in turn, then returns. */
typedef unsigned long long UINTN;
typedef unsigned short CHAR16;

typedef struct TEXT_OUT TEXT_OUT;
struct TEXT_OUT {
    void *Reset;
    UINTN (*OutputString)(TEXT_OUT *, CHAR16 *);
    void *TestString, *QueryMode, *SetMode;
    UINTN (*SetAttribute)(TEXT_OUT *, UINTN);
    UINTN (*ClearScreen)(TEXT_OUT *);
    UINTN (*SetCursorPosition)(TEXT_OUT *, UINTN, UINTN);
};

typedef struct {
    char Hdr[24];
    void *vendor;
    UINTN revision;
    void *in_handle, *con_in, *out_handle;
    TEXT_OUT *ConOut;
} SYSTEM_TABLE;

static void type(TEXT_OUT *out, const CHAR16 *s)
{
    for (; *s; s++) {
        CHAR16 one[2] = {*s, 0};
        out->OutputString(out, one);
    }
}

UINTN efi_main(void *image, SYSTEM_TABLE *st)
{
    static const CHAR16 *names[3] =
        {L"alpha.iso", L"bravo.iso", L"charlie.iso"};
    TEXT_OUT *out = st->ConOut;
    UINTN selected, row;
    (void)image;

    out->ClearScreen(out);
    for (selected = 0; selected < 3; selected++) {
        for (row = 0; row < 3; row++) {
            out->SetCursorPosition(out, 2, 4 + row);
            out->SetAttribute(out, row == selected ? 0x70 : 0x07);
            type(out, names[row]);
        }
        out->SetAttribute(out, 0x07);
        out->SetCursorPosition(out, 0, 20);
    }
    return 0;
}
