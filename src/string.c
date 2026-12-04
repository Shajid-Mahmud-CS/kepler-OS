/* string.c - String utility implementations */
#include "string.h"

size_t strlen(const char *str) {
    size_t len = 0;
    while (str[len]) {
        len++;
    }
    return len;
}

int strcmp(const char *str1, const char *str2) {
    while (*str1 && (*str1 == *str2)) {
        str1++;
        str2++;
    }
    return *(unsigned char *)str1 - *(unsigned char *)str2;
}

char *strcpy(char *dest, const char *src) {
    char *original_dest = dest;
    while ((*dest++ = *src++));
    return original_dest;
}

/* --- Helpers added for the lab project -----------------------------------
   The kernel has no libc, so every helper we need must live here. These are
   intentionally tiny and easy to audit (important in kernel code). */

size_t strncmp(const char *a, const char *b, size_t n) {
    while (n && *a && (*a == *b)) {
        a++;
        b++;
        n--;
    }
    if (n == 0) {
        return 0;               /* first n characters matched */
    }
    return *(unsigned char *)a - *(unsigned char *)b;
}

char *strncpy(char *dest, const char *src, size_t n) {
    size_t i = 0;
    for (; i < n && src[i]; i++) {
        dest[i] = src[i];
    }
    for (; i < n; i++) {
        dest[i] = '\0';         /* pad remainder so strings stay terminated */
    }
    return dest;
}

void *memset(void *dst, uint8_t value, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    while (n--) {
        *p++ = value;
    }
    return dst;
}

void *memcpy(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    while (n--) {
        *d++ = *s++;
    }
    return dst;
}

char *itoa(uint32_t value, char *buf, uint32_t base) {
    char tmp[16];
    uint32_t i = 0;
    uint32_t j = 0;
    const char *digits = "0123456789abcdef";

    if (base != 10 && base != 16) {
        base = 10;              /* defensive: only the bases we use */
    }
    if (value == 0) {
        buf[0] = '0';
        buf[1] = '\0';
        return buf;
    }
    while (value) {
        tmp[i++] = digits[value % base];
        value /= base;
    }
    while (i) {
        buf[j++] = tmp[--i];
    }
    buf[j] = '\0';
    return buf;
}
