/* Bounded UI formatting for the vendor C library, which has no snprintf.
 * Supports our string/character/integer formats, never floats or allocation. */
#ifndef CT_FORMAT_H
#define CT_FORMAT_H
#include <stddef.h>
int ct_format(char *out,size_t capacity,const char *format,...)
    __attribute__((format(printf,3,4)));
#endif
