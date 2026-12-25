#ifndef MEM_H
#define MEM_H
#include <types.h>

#define BITS_PER_ELEMENT 32
#define HEAPS 2
#define FREE_SPACES 0x200
#define ALLOCATIONS 0x200

#if defined(__i386__)
void *const kernel_heap = (void *)0xD0000000U;
void *const kernel_stack = (void *)0xE0000000U;
void *const userspace_heap = (void *)0x40000000U;
void *const userspace_stack = (void *)0x80000000U;
#else
void *const kernel_heap = (void *)0x1800000000ULL;
void *const kernel_stack = (void *)0x2000000000ULL;
void *const userspace_heap = (void *)0x4000000000ULL;
void *const userspace_stack = (void *)0x5000000000ULL;
#endif

typedef struct {
    void *addr;
    size_t size;
} mem_t;

mem_t freespace[HEAPS][FREE_SPACES];
mem_t allocations[HEAPS][ALLOCATIONS];

#endif
