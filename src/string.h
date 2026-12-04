/* string.h - Minimal string/memory utilities for a freestanding kernel */
#ifndef STRING_H
#define STRING_H

#include "types.h"

size_t strlen(const char *str);
int    strcmp(const char *str1, const char *str2);
char  *strcpy(char *dest, const char *src);

/* Added for the OS lab project: safe bounded copies and number formatting. */
size_t strncmp(const char *a, const char *b, size_t n);
char  *strncpy(char *dest, const char *src, size_t n);
void  *memset(void *dst, uint8_t value, size_t n);
void  *memcpy(void *dst, const void *src, size_t n);

/* Convert an unsigned 32-bit value to a decimal (or base-16) string.
   `base` must be 10 or 16. Returns `buf`. */
char *itoa(uint32_t value, char *buf, uint32_t base);

#endif
