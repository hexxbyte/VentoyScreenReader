/* The few C library functions SVOX Pico needs, for UEFI on x86-64.
 * "Files" are the two voice data blocks built into the program. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>

int _fltused = 0x9875;

void *memcpy(void *d, const void *s, size_t n)
{
    unsigned char *a = d;
    const unsigned char *b = s;
    while (n--) *a++ = *b++;
    return d;
}

void *memmove(void *d, const void *s, size_t n)
{
    unsigned char *a = d;
    const unsigned char *b = s;
    if (a <= b) return memcpy(d, s, n);
    while (n--) a[n] = b[n];
    return d;
}

void *memset(void *d, int c, size_t n)
{
    unsigned char *a = d;
    while (n--) *a++ = (unsigned char)c;
    return d;
}

int memcmp(const void *a, const void *b, size_t n)
{
    const unsigned char *x = a, *y = b;
    for (; n; n--, x++, y++)
        if (*x != *y) return *x - *y;
    return 0;
}

size_t strlen(const char *s)
{
    size_t n = 0;
    while (s[n]) n++;
    return n;
}

char *strcpy(char *d, const char *s)
{
    memcpy(d, s, strlen(s) + 1);
    return d;
}

char *strncpy(char *d, const char *s, size_t n)
{
    size_t i;
    for (i = 0; i < n && s[i]; i++) d[i] = s[i];
    for (; i < n; i++) d[i] = 0;
    return d;
}

char *strcat(char *d, const char *s)
{
    strcpy(d + strlen(d), s);
    return d;
}

char *strchr(const char *s, int c)
{
    for (;; s++) {
        if (*s == (char)c) return (char *)s;
        if (!*s) return 0;
    }
}

int strncmp(const char *a, const char *b, size_t n)
{
    for (; n; n--, a++, b++)
        if (*a != *b || !*a)
            return (unsigned char)*a - (unsigned char)*b;
    return 0;
}

int strcmp(const char *a, const char *b)
{
    return strncmp(a, b, (size_t)-1);
}

char *strstr(const char *h, const char *needle)
{
    size_t n = strlen(needle);
    if (!n) return (char *)h;
    for (; *h; h++)
        if (!strncmp(h, needle, n)) return (char *)h;
    return 0;
}

int atoi(const char *s)
{
    int sign = 1, v = 0;
    while (*s == ' ' || (*s >= '\t' && *s <= '\r')) s++;
    if (*s == '+' || *s == '-') sign = *s++ == '-' ? -1 : 1;
    while (*s >= '0' && *s <= '9') v = v * 10 + (*s++ - '0');
    return sign * v;
}

/* Pico formats only diagnostic messages: %s %c %d %i %u, no field widths. */
int vsprintf(char *out, const char *format, va_list args)
{
    char *o = out;
    for (; *format; format++) {
        if (*format != '%') { *o++ = *format; continue; }
        format++;
        while (*format && strchr("-+ #0123456789.lh", *format)) format++;
        if (*format == 's') {
            const char *s = va_arg(args, const char *);
            while (s && *s) *o++ = *s++;
        } else if (*format == 'c') {
            *o++ = (char)va_arg(args, int);
        } else if (*format == 'd' || *format == 'i' || *format == 'u') {
            unsigned v = va_arg(args, unsigned);
            char digits[12];
            int n = 0;
            if (*format != 'u' && (int)v < 0) { *o++ = '-'; v = 0u - v; }
            do { digits[n++] = (char)('0' + v % 10); v /= 10; } while (v);
            while (n) *o++ = digits[--n];
        } else if (*format) {
            *o++ = *format;
        } else {
            break;
        }
    }
    *o = 0;
    return (int)(o - out);
}

int sprintf(char *out, const char *format, ...)
{
    va_list args;
    int n;
    va_start(args, format);
    n = vsprintf(out, format, args);
    va_end(args);
    return n;
}

/* Math, using the processor's own instructions. */
double fabs(double x) { return __builtin_fabs(x); }

double sqrt(double x)
{
    double r;
    __asm__("sqrtsd %1, %0" : "=x"(r) : "x"(x));
    return r;
}

double sin(double x)
{
    double r;
    __asm__("fsin" : "=t"(r) : "0"(x));
    return r;
}

double cos(double x)
{
    double r;
    __asm__("fcos" : "=t"(r) : "0"(x));
    return r;
}

double exp(double x)
{
    double y = x * 1.4426950408889634074, fraction, power;
    union { unsigned long long bits; double value; } scale;
    long long whole;
    if (y != y) return y;
    if (y < -1022.0) return 0.0;
    if (y > 1023.0) y = 1023.0;
    whole = (long long)y;
    fraction = y - (double)whole; /* between -1 and 1, as f2xm1 requires */
    __asm__("f2xm1" : "=t"(power) : "0"(fraction));
    scale.bits = (unsigned long long)(whole + 1023) << 52;
    return (power + 1.0) * scale.value;
}

clock_t clock(void) { return 0; }

/* Read-only "files" in memory. */
extern const unsigned char voice_ta[], voice_ta_end[];
extern const unsigned char voice_sg[], voice_sg_end[];

struct mem_file {
    const unsigned char *data;
    size_t size, pos;
    int used, eof;
};

static struct mem_file files[4];

FILE *fopen(const char *name, const char *mode)
{
    const unsigned char *data, *end;
    int i;
    if (mode[0] != 'r') return 0;
    if (!strcmp(name, "en-US_ta.bin")) { data = voice_ta; end = voice_ta_end; }
    else if (!strcmp(name, "en-US_lh0_sg.bin")) { data = voice_sg; end = voice_sg_end; }
    else return 0;
    for (i = 0; i < 4; i++) {
        if (files[i].used) continue;
        files[i].data = data;
        files[i].size = (size_t)(end - data);
        files[i].pos = 0;
        files[i].used = 1;
        files[i].eof = 0;
        return &files[i];
    }
    return 0;
}

int fclose(FILE *f) { f->used = 0; return 0; }

size_t fread(void *p, size_t size, size_t count, FILE *f)
{
    size_t left, n;
    if (!size || !count) return 0;
    left = (f->size - f->pos) / size;
    n = count;
    if (n > left) { n = left; f->eof = 1; }
    memcpy(p, f->data + f->pos, n * size);
    f->pos += n * size;
    return n;
}

size_t fwrite(const void *p, size_t size, size_t count, FILE *f)
{
    (void)p; (void)size; (void)count; (void)f;
    return 0;
}

int fseek(FILE *f, long offset, int origin)
{
    long long base = origin == SEEK_CUR ? (long long)f->pos
                   : origin == SEEK_END ? (long long)f->size : 0;
    long long target = base + offset;
    if (target < 0 || target > (long long)f->size) return -1;
    f->pos = (size_t)target;
    f->eof = 0;
    return 0;
}

long ftell(FILE *f) { return (long)f->pos; }

int fgetc(FILE *f)
{
    if (f->pos >= f->size) { f->eof = 1; return EOF; }
    return f->data[f->pos++];
}

int feof(FILE *f) { return f->eof; }
int fflush(FILE *f) { (void)f; return 0; }
int fgetpos(FILE *f, fpos_t *pos) { *pos = (fpos_t)f->pos; return 0; }
int fsetpos(FILE *f, const fpos_t *pos) { return fseek(f, (long)*pos, SEEK_SET); }
void clearerr(FILE *f) { f->eof = 0; }
