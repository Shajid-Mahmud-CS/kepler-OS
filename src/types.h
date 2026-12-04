/* types.h - Basic type definitions (freestanding, no libc) */
#ifndef TYPES_H
#define TYPES_H

typedef unsigned int   uint32_t;
typedef unsigned short uint16_t;
typedef unsigned char  uint8_t;
typedef int            int32_t;
typedef short          int16_t;
typedef char           int8_t;

typedef uint32_t size_t;
typedef uint32_t uintptr_t;

/* C23 reserves `bool`, so use our own name to stay version-independent. */
typedef uint8_t bool_t;
#define true  1
#define false 0

#define NULL  ((void*)0)

/* Common limits used by the memory / process / scheduler modules. */
#define MAX_PROCESSES 8

#endif
