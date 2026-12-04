/* memory.h - Memory manager interface for kacchiOS
 *
 * One free list serves both the heap and the process stacks. This is the
 * simple shape: a block of memory is either allocated or on the free list,
 * and every block starts with a header that records its size. Everything
 * else (splitting, merging, first/best fit) follows from that one idea.
 */
#ifndef MEMORY_H
#define MEMORY_H

#include "types.h"

/* ---- Heap API ---------------------------------------------------------- */
void  mem_init(void);                 /* call once, before any allocation   */
void *kmalloc(uint32_t size);         /* allocate `size` bytes (NULL if out)*/
void  kfree(void *ptr);               /* release a previous kmalloc result  */
void *kcalloc(uint32_t count, uint32_t size); /* zeroed allocation          */

uint32_t mem_total(void);             /* bytes managed by the allocator     */
uint32_t mem_used(void);              /* bytes currently allocated          */
uint32_t mem_free(void);              /* bytes available                    */
void     mem_dump(void);              /* serial debug output                */

/* ---- Stack API --------------------------------------------------------- */
#define PROC_STACK_SIZE 0x1000        /* 4 KiB per process stack */

uint32_t *stack_alloc(void);          /* returns the TOP of a fresh stack   */
void      stack_free(uint32_t *top);  /* return a stack to the free list    */

#endif
