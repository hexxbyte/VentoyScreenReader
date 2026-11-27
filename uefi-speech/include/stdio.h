#pragma once
/* Only what SVOX Pico uses; implemented in pico_libc.c. */
#include <stdarg.h>
#include <stddef.h>
typedef struct mem_file FILE;
typedef long long fpos_t;
#define EOF (-1)
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#define stdin ((FILE *)0)
#define stdout ((FILE *)0)
#define stderr ((FILE *)0)
FILE *fopen(const char *name, const char *mode);
int fclose(FILE *f);
size_t fread(void *p, size_t size, size_t count, FILE *f);
size_t fwrite(const void *p, size_t size, size_t count, FILE *f);
int fseek(FILE *f, long offset, int origin);
long ftell(FILE *f);
int fgetc(FILE *f);
int feof(FILE *f);
int fflush(FILE *f);
int fgetpos(FILE *f, fpos_t *pos);
int fsetpos(FILE *f, const fpos_t *pos);
void clearerr(FILE *f);
int sprintf(char *out, const char *format, ...);
int vsprintf(char *out, const char *format, va_list args);
int printf(const char *format, ...);
int fprintf(FILE *f, const char *format, ...);
