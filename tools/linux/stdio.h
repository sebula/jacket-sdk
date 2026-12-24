/* stdio.h: the few C library declarations ptx2cubin.c needs, for building it on a Mac with no Linux headers (ptx2cubin.sh).
   Standard C, written by hand; the functions are in the C library of Jacket's Linux root. */
#pragma once
#include <stddef.h>
typedef struct _IO_FILE FILE;
extern FILE *stderr;
enum { SEEK_SET = 0, SEEK_END = 2 };
FILE *fopen(const char *, const char *); int fclose(FILE *); int fseek(FILE *, long, int); long ftell(FILE *); void rewind(FILE *);
size_t fread(void *, size_t, size_t, FILE *); size_t fwrite(const void *, size_t, size_t, FILE *);
int fprintf(FILE *, const char *, ...); void perror(const char *);
