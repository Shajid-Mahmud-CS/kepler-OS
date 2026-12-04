/* memory.c - Baremetal memory manager
 *
 * One free list. One rule. Every block of memory carries a two-word header:
 *
 *     +----------------+ <- struct memblk
 *     | size | next    |
 *     +----------------+
 *     | ... payload ...| <- the pointer given to the caller
 *     +----------------+
 *
 * `size` counts the WHOLE block (header included) and is always a multiple
 * of 8. Because allocated blocks keep their header too, kfree(ptr) can step
 * back to the header and know the size by itself; the caller never has to
 * remember it.
 *
 * Heap allocations are best fit: the smallest free block that fits
 * (less fragmentation than first fit). Stacks come from the HIGH end
 * (last fit), so stacks live at the top of memory and grow down, like a
 * real process stack.
 *
 * This is deliberately small: one list, best fit, split, merge. That is the
 * entire allocator.
 */
#include "memory.h"
#include "serial.h"
#include "string.h"

#define HEAP_SIZE  (1024u * 1024u)   /* 1 MiB of memory to manage          */
#define MIN_BLOCK  8u                /* all sizes are multiples of 8       */
#define HDR_SIZE   ((uint32_t)sizeof(memblk_t))
#define ALIGN8(x)  (((x) + 7u) & ~7u)

typedef struct memblk {
    uint32_t       size;             /* whole block, header included       */
    struct memblk *next;             /* next free block, or 0              */
} memblk_t;

/* The memory we manage: a fixed 1 MiB array. The linker puts it in .bss and
 * boot.S clears it. */
static uint8_t   region[HEAP_SIZE] __attribute__((aligned(8)));
static memblk_t *free_list = NULL;   /* kept sorted by address             */

/* ------------------------------------------------------------------------ */
/* Free-list helpers                                                        */
/* ------------------------------------------------------------------------ */

/* Put `b` on the free list, keeping the list sorted by address. */
static void list_insert(memblk_t *b) {
    memblk_t *prev = NULL;
    memblk_t *cur  = free_list;

    while (cur && cur < b) {
        prev = cur;
        cur = cur->next;
    }
    b->next = cur;
    if (prev) {
        prev->next = b;
    } else {
        free_list = b;
    }
}

/* Take `b` off the free list. */
static void list_remove(memblk_t *b) {
    memblk_t **pp = &free_list;
    while (*pp && *pp != b) {
        pp = &(*pp)->next;
    }
    if (*pp) {
        *pp = b->next;
    }
    b->next = NULL;
}

/* ------------------------------------------------------------------------ */
/* Initialisation                                                           */
/* ------------------------------------------------------------------------ */

/* Make the whole region one big free block. Call once before any allocation. */
void mem_init(void) {
    memblk_t *first = (memblk_t *)region;

    first->size = HEAP_SIZE;
    first->next = NULL;
    free_list   = first;
}

/* ------------------------------------------------------------------------ */
/* Heap: best fit                                                           */
/* ------------------------------------------------------------------------ */

/* Fit `b` to `want` bytes and return the leftover tail to the free list.
 * If the leftover would be too small to be a block, hand over the whole block
 * instead (a few wasted bytes are cheaper than a useless block). */
static memblk_t *split_off(memblk_t *b, uint32_t want) {
    uint32_t rest = b->size - want;

    if (rest < MIN_BLOCK) {
        return b;
    }
    b->size = want;

    memblk_t *tail = (memblk_t *)((uint8_t *)b + want);
    tail->size = rest;
    list_insert(tail);
    return b;
}

void *kmalloc(uint32_t size) {
    uint32_t want = ALIGN8(size + HDR_SIZE);
    memblk_t *best = NULL;

    if (want < MIN_BLOCK) {
        want = MIN_BLOCK;
    }

    /* Best fit: the smallest free block that is big enough. It wastes less
     * memory than first fit and is still a single pass over the list. */
    for (memblk_t *b = free_list; b; b = b->next) {
        if (b->size >= want && (!best || b->size < best->size)) {
            best = b;
        }
    }
    if (!best) {
        return NULL;                    /* out of memory                     */
    }

    list_remove(best);
    best = split_off(best, want);
    return (uint8_t *)best + HDR_SIZE;  /* payload starts after the header   */
}

void kfree(void *ptr) {
    memblk_t *b;
    memblk_t *prev = NULL;
    memblk_t *next = free_list;

    if (!ptr) {
        return;
    }
    b = (memblk_t *)((uint8_t *)ptr - HDR_SIZE);

    /* Reject anything that is not a header inside our own region. */
    if ((uint8_t *)b < region || (uint8_t *)b >= region + HEAP_SIZE) {
        return;
    }
    /* A real header is 8-byte aligned and its size is a multiple of 8. */
    if (((uint32_t)b & 7u) || (b->size & 7u) || b->size < MIN_BLOCK) {
        return;
    }

    /* Walk the sorted list to find where `b` belongs. */
    while (next && next < b) {
        prev = next;
        next = next->next;
    }
    if (next == b) {
        return;                         /* already free: ignore double free  */
    }

    b->next = next;
    if (prev) {
        prev->next = b;
    } else {
        free_list = b;
    }

    /* Merge with the physically following block if it is free. */
    if (next && (uint8_t *)b + b->size == (uint8_t *)next) {
        b->size += next->size;
        b->next  = next->next;
    }
    /* Merge with the physically preceding block if it is free. */
    if (prev && (uint8_t *)prev + prev->size == (uint8_t *)b) {
        prev->size += b->size;
        prev->next  = b->next;
    }
}

void *kcalloc(uint32_t count, uint32_t size) {
    uint32_t bytes = count * size;
    void *p = kmalloc(bytes);

    if (p) {
        memset(p, 0, bytes);
    }
    return p;
}

/* ------------------------------------------------------------------------ */
/* Stacks: last fit from the high end                                       */
/* ------------------------------------------------------------------------ */

/* One frame is its payload plus the header that will describe it. */
#define FRAME_SIZE ALIGN8(PROC_STACK_SIZE + HDR_SIZE)

uint32_t *stack_alloc(void) {
    memblk_t *used = NULL;

    /* Last fit: the highest free block that is big enough. */
    for (memblk_t *b = free_list; b; b = b->next) {
        if (b->size >= FRAME_SIZE) {
            used = b;
        }
    }
    if (!used) {
        return NULL;
    }

    list_remove(used);

    /* Leave the low part on the free list and carve the frame from the top. */
    uint32_t rest = used->size - FRAME_SIZE;
    memblk_t *frame;

    if (rest >= MIN_BLOCK) {
        used->size = rest;
        list_insert(used);
        frame = (memblk_t *)((uint8_t *)used + rest);
        frame->size = FRAME_SIZE;
    } else {
        frame = used;                   /* keep the whole block as the frame */
    }

    /* Return one past the end: the stack grows down towards the header. */
    return (uint32_t *)((uint8_t *)frame + FRAME_SIZE);
}

void stack_free(uint32_t *top) {
    /* The frame header sits exactly FRAME_SIZE below the returned top. */
    memblk_t *frame = (memblk_t *)((uint8_t *)top - FRAME_SIZE);

    kfree((uint8_t *)frame + HDR_SIZE);  /* kfree takes the payload address  */
}

/* ------------------------------------------------------------------------ */
/* Statistics and debug output                                              */
/* ------------------------------------------------------------------------ */

uint32_t mem_total(void) {
    return HEAP_SIZE;
}

uint32_t mem_free(void) {
    uint32_t total = 0;
    for (memblk_t *b = free_list; b; b = b->next) {
        total += b->size;
    }
    return total;
}

uint32_t mem_used(void) {
    return HEAP_SIZE - mem_free();
}

static void put_uint(uint32_t value) {
    char num[16];
    serial_puts(itoa(value, num, 10));
}

void mem_dump(void) {
    serial_puts("  total : "); put_uint(mem_total()); serial_puts(" bytes\n");
    serial_puts("  used  : "); put_uint(mem_used());  serial_puts(" bytes\n");
    serial_puts("  free  : "); put_uint(mem_free());  serial_puts(" bytes\n");
    serial_puts("  stacks: "); put_uint(PROC_STACK_SIZE); serial_puts(" bytes each\n");
}
