#include <types.h>
#include <stdlib.h>
  
#include <diagnostics.h>
#include <memory.h>
#include <string.h>
#include <globals.h>
#include "memory.h"
#include <syscall.h>
#include <tosaithe.h>
#ifndef CEILING
#define CEILING(a, b) (((a) + (b) - 1) / (b))
#endif


#ifndef ANGOS_PHYS_MEMORY_ONLY
static void memory_merge_free_spaces(int heap) {
        bool merged;
        do {
                merged = false;
                for (int i = 0; i < FREE_SPACES && !merged; ++i) {
                        if (freespace[heap][i].size == 0)
                                continue;
                        u64 i_start = (u64)freespace[heap][i].addr;
                        u64 i_end = i_start + freespace[heap][i].size;
                        for (int j = i + 1; j < FREE_SPACES; ++j) {
                                if (freespace[heap][j].size == 0)
                                        continue;
                                u64 j_start = (u64)freespace[heap][j].addr;
                                u64 j_end = j_start + freespace[heap][j].size;
                                if (i_end == j_start) {
                                        freespace[heap][i].size += freespace[heap][j].size;
                                        freespace[heap][j].addr = 0;
                                        freespace[heap][j].size = 0;
                                        merged = true;
                                        break;
                                }
                                if (j_end == i_start) {
                                        freespace[heap][i].addr = freespace[heap][j].addr;
                                        freespace[heap][i].size += freespace[heap][j].size;
                                        freespace[heap][j].addr = 0;
                                        freespace[heap][j].size = 0;
                                        merged = true;
                                        break;
                                }
                        }
                }
        } while (merged);
}

static bool memory_add_free_space(int heap, u64 address, size_t size) {
        int empty = -1;
        bool attached = false;
        for (int i = 0; i < FREE_SPACES; ++i) {
                if (freespace[heap][i].size == 0) {
                        if (empty < 0)
                                empty = i;
                        continue;
                }
                u64 start = (u64)freespace[heap][i].addr;
                u64 end = start + freespace[heap][i].size;
                if (end == address) {
                        freespace[heap][i].size += size;
                        attached = true;
                        break;
                }
                if (address + size == start) {
                        freespace[heap][i].addr = (void *)address;
                        freespace[heap][i].size += size;
                        attached = true;
                        break;
                }
        }
        if (!attached) {
                if (empty < 0) {
                        memory_merge_free_spaces(heap);
                        for (int i = 0; i < FREE_SPACES; ++i) {
                                if (freespace[heap][i].size == 0) {
                                        empty = i;
                                        break;
                                }
                        }
                }
                if (empty < 0)
                        return false;
                freespace[heap][empty].addr = (void *)address;
                freespace[heap][empty].size = size;
        }
        memory_merge_free_spaces(heap);
        return true;
}

/*
	Allocate virtual memory from a heap
*/
void *malloc_heap(size_t size, int heap) {
        if (heap < 0 || heap >= HEAPS || size == 0 ||
            (u64)size > ~(u64)0 - 15U)
                return 0;

        size = (size + 15U) & ~(size_t)15U;

        int allocation = -1;
        for (int i = 0; i < ALLOCATIONS; ++i) {
                if (allocations[heap][i].size == 0) {
                        allocation = i;
                        break;
                }
        }
        if (allocation < 0) {
                diagnostics_log("Memory: allocation table is full.");
                return 0;
        }

        int space = -1;
        for (int i = 0; i < FREE_SPACES; ++i) {
                if (freespace[heap][i].size >= size) {
                        space = i;
                        break;
                }
        }
        if (space < 0)
                return 0;

        void *addr = freespace[heap][space].addr;
        if ((u64)addr > ~(u64)0 - size)
                return 0;

        freespace[heap][space].addr = (void *)((u64)addr + size);
        freespace[heap][space].size -= size;
        allocations[heap][allocation].addr = addr;
        allocations[heap][allocation].size = size;

        u64 first_page = (u64)addr & ~(u64)(PAGE_SIZE - 1);
        u64 end_page = ((u64)addr + size - 1) & ~(u64)(PAGE_SIZE - 1);
        for (u64 page_addr = first_page;; page_addr += PAGE_SIZE) {
                void *virt = (void *)page_addr;
                if (find_physaddr(virt)) {
                        if (page_addr == end_page)
                                break;
                        continue;
                }
                void *phys = phys_page_alloc();
                if (!phys) {
                        diagnostics_log("Memory: no physical page was available for a heap mapping.");
                        free(addr);
                        return 0;
                }
                bool mapped = heap == 1
                        ? map_user_page(phys, virt)
                        : map_page(phys, virt);

                if (!mapped || !find_physaddr(virt)) {
                        phys_page_free(phys);
                        diagnostics_log("Memory: virtual page mapping failed during heap allocation.");
                        free(addr);
                        return 0;
                }
                if (page_addr == end_page)
                        break;
        }
        return addr;
}

/*
	Allocate memory from the kernel heap
*/
void *malloc(size_t size) {
	return malloc_heap(size, 0);
}

/*
	Frees memory allocated from malloc
*/
void free(void *addr) {
        if (!addr)
                return;

        u64 address = (u64)addr;
        int heap = -1;
        if (address >= (u64)kernel_heap && address < (u64)kernel_stack)
                heap = 0;
        else if (address >= (u64)userspace_heap && address < (u64)userspace_stack)
                heap = 1;
        else
                return;

        int allocation = -1;
        size_t size = 0;
        for (int i = 0; i < ALLOCATIONS; ++i) {
                if (allocations[heap][i].size != 0 && allocations[heap][i].addr == addr) {
                        allocation = i;
                        size = allocations[heap][i].size;
                        break;
                }
        }
        if (allocation < 0)
                return;

        if (!memory_add_free_space(heap, address, size)) {
                diagnostics_log("Memory: free-space table is full; allocation remains tracked.");
                return;
        }

        allocations[heap][allocation].addr = 0;
        allocations[heap][allocation].size = 0;

        u64 first_page = address & ~(u64)(PAGE_SIZE - 1);
        u64 end_page = (address + size - 1) & ~(u64)(PAGE_SIZE - 1);
        for (u64 page_addr = first_page;; page_addr += PAGE_SIZE) {
                bool used = false;
                u64 page_last = page_addr + PAGE_SIZE - 1;
                for (int i = 0; i < ALLOCATIONS; ++i) {
                        if (allocations[heap][i].size == 0)
                                continue;
                        u64 other_start = (u64)allocations[heap][i].addr;
                        u64 other_last = other_start + allocations[heap][i].size - 1;
                        if (other_start <= page_last && other_last >= page_addr) {
                                used = true;
                                break;
                        }
                }
                if (!used) {
                        void *phys = find_physaddr((void *)page_addr);
                        if (phys && unmap_page((void *)page_addr))
                                phys_page_free((void *)((u64)phys & ~(u64)(PAGE_SIZE - 1)));
                }
                if (page_addr == end_page)
                        break;
        }
}


#endif

#if defined(__i386__)
static bool phys_direct_map_enabled;
#endif

void phys_memory_set_direct_map(bool enabled) {
#if defined(__i386__)
        phys_direct_map_enabled = enabled;
#else
        (void)enabled;
#endif
}

void *phys_to_virt(void *physical) {
#if defined(__i386__)
        u64 address = (u64)(uintptr_t)physical;
        if (phys_direct_map_enabled && address < PHYS_DIRECT_MAP_LIMIT)
                return (void *)(uintptr_t)(PHYS_DIRECT_MAP_BASE + address);
#endif
        return physical;
}

void *virt_to_phys(void *virtual_address) {
#if defined(__i386__)
        u64 address = (u64)(uintptr_t)virtual_address;
        if (phys_direct_map_enabled && address >= PHYS_DIRECT_MAP_BASE)
                return (void *)(uintptr_t)(address - PHYS_DIRECT_MAP_BASE);
#endif
        return virtual_address;
}

#define MAX_PHYS_REGIONS 512

typedef struct {
        u64 base;
        u64 pages;
} phys_region_t;

static phys_region_t managed_regions[MAX_PHYS_REGIONS];
static phys_region_t free_regions[MAX_PHYS_REGIONS];

static size_t managed_region_count;
static size_t free_region_count;

static u64 phys_total_pages;
static u64 phys_free_pages_count;

static void phys_sort_and_merge(phys_region_t *regions, size_t *count) {
        for (size_t i = 1; i < *count; ++i) {
                phys_region_t value = regions[i];
                size_t j = i;

                while (j > 0 && regions[j - 1].base > value.base) {
                        regions[j] = regions[j - 1];
                        --j;
                }

                regions[j] = value;
        }

        size_t out = 0;

        for (size_t i = 0; i < *count; ++i) {
                if (regions[i].pages == 0)
                        continue;

                u64 current_end = regions[i].base + regions[i].pages * PAGE_SIZE;

                if (out == 0) {
                        regions[out++] = regions[i];
                        continue;
                }

                u64 previous_end = regions[out - 1].base + regions[out - 1].pages * PAGE_SIZE;

                if (regions[i].base <= previous_end) {
                        if (current_end > previous_end)
                                regions[out - 1].pages = (current_end - regions[out - 1].base) / PAGE_SIZE;
                        continue;
                }

                regions[out++] = regions[i];
        }

        *count = out;
}

static bool phys_managed(u64 addr) {
        for (size_t i = 0; i < managed_region_count; ++i) {
                u64 begin = managed_regions[i].base;
                u64 end =
                        begin +
                        managed_regions[i].pages * PAGE_SIZE;

                if (addr >= begin && addr < end)
                        return true;
        }

        return false;
}

static bool phys_free_already(u64 addr) {
        for (size_t i = 0; i < free_region_count; ++i) {
                u64 begin = free_regions[i].base;
                u64 end =
                        begin +
                        free_regions[i].pages * PAGE_SIZE;

                if (addr >= begin && addr < end)
                        return true;
        }

        return false;
}

static bool phys_insert_free_page(u64 addr) {
        size_t pos = 0;

        while (pos < free_region_count &&
               free_regions[pos].base < addr)
                ++pos;

        if (pos > 0) {
                phys_region_t *prev = &free_regions[pos - 1];
                u64 prev_end =
                        prev->base + prev->pages * PAGE_SIZE;

                if (prev_end == addr) {
                        ++prev->pages;

                        if (pos < free_region_count &&
                            addr + PAGE_SIZE == free_regions[pos].base) {
                                prev->pages += free_regions[pos].pages;

                                for (size_t i = pos;
                                     i + 1 < free_region_count;
                                     ++i) {
                                        free_regions[i] = free_regions[i + 1];
                                }

                                --free_region_count;
                        }

                        return true;
                }
        }

        if (pos < free_region_count &&
            addr + PAGE_SIZE == free_regions[pos].base) {
                free_regions[pos].base = addr;
                ++free_regions[pos].pages;
                return true;
        }

        if (free_region_count >= MAX_PHYS_REGIONS)
                return false;

        for (size_t i = free_region_count; i > pos; --i)
                free_regions[i] = free_regions[i - 1];

        free_regions[pos].base = addr;
        free_regions[pos].pages = 1;
        ++free_region_count;

        return true;
}

void phys_memory_init(const tosaithe_loader_data *loader_data) {
        managed_region_count = 0;
        free_region_count = 0;
        phys_total_pages = 0;
        phys_free_pages_count = 0;
#if defined(__i386__)
        phys_direct_map_enabled = false;
#endif

        if (!loader_data || !loader_data->memmap)
                return;

        u32 invalid_entries = 0;

        for (u32 i = 0; i < loader_data->memmap_entries; ++i) {
                const tsbp_mmap_entry *entry = &loader_data->memmap[i];

                if (entry->type != TSBP_MMAP_USABLE)
                        continue;

                u64 begin = (u64)entry->base;
                u64 length = (u64)entry->length;
                u64 address_limit = ~(u64)0;

                if (length == 0 ||
                    begin > address_limit - length ||
                    begin > address_limit - (PAGE_SIZE - 1)) {
                        ++invalid_entries;
                        continue;
                }

                u64 end = begin + length;
#if defined(__i386__)
                if (begin >= PHYS_DIRECT_MAP_LIMIT)
                        continue;
                if (end > PHYS_DIRECT_MAP_LIMIT)
                        end = PHYS_DIRECT_MAP_LIMIT;
#endif

                begin = (begin + PAGE_SIZE - 1) & ~(u64)(PAGE_SIZE - 1);
                end &= ~(u64)(PAGE_SIZE - 1);

                if (end <= begin)
                        continue;

                if (begin == 0) {
                        if (end <= PAGE_SIZE)
                                continue;

                        begin = PAGE_SIZE;
                }

                u64 pages = (end - begin) / PAGE_SIZE;

                if (managed_region_count >= MAX_PHYS_REGIONS) {
                        diagnostics_log("Memory: usable memory map exceeds the region limit.");
                        break;
                }

                managed_regions[managed_region_count].base = begin;
                managed_regions[managed_region_count].pages = pages;
                ++managed_region_count;
        }

        if (invalid_entries != 0)
                diagnostics_log("Memory: skipped invalid or overflowing memory-map entries.");

        phys_sort_and_merge(managed_regions, &managed_region_count);

        for (u32 i = 0; i < loader_data->memmap_entries; ++i) {
                const tsbp_mmap_entry *entry = &loader_data->memmap[i];
                if (entry->type == TSBP_MMAP_USABLE || entry->length == 0)
                        continue;

                u64 base = entry->base;
                u64 limit = ~(u64)0;
                u64 end = entry->length > limit - base ? limit : base + entry->length;
                u64 start = base & ~(u64)(PAGE_SIZE - 1);
                if (end & (PAGE_SIZE - 1))
                        end = end > limit - (PAGE_SIZE - 1) ? limit & ~(u64)(PAGE_SIZE - 1) :
                                (end + PAGE_SIZE - 1) & ~(u64)(PAGE_SIZE - 1);

                size_t out = 0;
                for (size_t j = 0; j < managed_region_count; ++j) {
                        u64 left = managed_regions[j].base;
                        u64 right = left + managed_regions[j].pages * PAGE_SIZE;
                        if (right <= start || left >= end) {
                                if (out >= MAX_PHYS_REGIONS) goto map_overflow;
                                free_regions[out++] = managed_regions[j];
                                continue;
                        }
                        if (left < start) {
                                if (out >= MAX_PHYS_REGIONS) goto map_overflow;
                                free_regions[out++] = (phys_region_t){left, (start - left) / PAGE_SIZE};
                        }
                        if (right > end) {
                                if (out >= MAX_PHYS_REGIONS) goto map_overflow;
                                free_regions[out++] = (phys_region_t){end, (right - end) / PAGE_SIZE};
                        }
                }
                memcpy(managed_regions, free_regions, out * sizeof(phys_region_t));
                managed_region_count = out;
        }

        for (size_t i = 0; i < managed_region_count; ++i) {
                free_regions[i] = managed_regions[i];
                phys_total_pages += managed_regions[i].pages;
        }
        free_region_count = managed_region_count;
        phys_free_pages_count = phys_total_pages;
        return;

map_overflow:
        managed_region_count = 0;
        free_region_count = 0;
        phys_total_pages = 0;
        phys_free_pages_count = 0;
        diagnostics_log("Memory: reserved memory map exceeds the region limit.");
}

void *phys_page_alloc_below(u64 address_limit) {
        if (address_limit < PAGE_SIZE)
                return 0;
#if defined(__i386__)
        if (address_limit > PHYS_DIRECT_MAP_LIMIT)
                address_limit = PHYS_DIRECT_MAP_LIMIT;
#endif

        for (size_t i = 0; i < free_region_count; ++i) {
                phys_region_t *region = &free_regions[i];

                if (region->pages == 0 || region->base >= address_limit)
                        continue;

                u64 addr = region->base;
                if (PAGE_SIZE > address_limit - addr)
                        continue;

                region->base += PAGE_SIZE;
                --region->pages;

                if (region->pages == 0) {
                        for (size_t j = i; j + 1 < free_region_count; ++j)
                                free_regions[j] = free_regions[j + 1];
                        --free_region_count;
                }

                --phys_free_pages_count;
                return (void *)addr;
        }

        return 0;
}

void *phys_page_alloc(void) {
#if defined(__i386__)
        return phys_page_alloc_below(0x100000000ULL);
#else
        return phys_page_alloc_below(~(u64)0);
#endif
}

void phys_page_free(void *addr) {
        u64 page = (u64)addr;

        if (page == 0 || (page & (PAGE_SIZE - 1)) != 0)
                return;

        if (!phys_managed(page))
                return;

        if (phys_free_already(page))
                return;

        if (!phys_insert_free_page(page))
                return;

        ++phys_free_pages_count;
}

u64 phys_memory_total_pages(void) {
        return phys_total_pages;
}

u64 phys_memory_free_pages(void) {
        return phys_free_pages_count;
}

bool phys_memory_get_stats(physical_memory_stats *stats) {
        if (!stats)
                return false;

        stats->total_pages = phys_total_pages;
        stats->free_pages = phys_free_pages_count;
        stats->allocated_pages = phys_total_pages - phys_free_pages_count;
        stats->managed_regions = managed_region_count;
        stats->free_regions = free_region_count;
        return true;
}


#ifndef ANGOS_PHYS_MEMORY_ONLY
/*
 * Combines contiguous free spaces into one entry
*/
void refresh_freespace(void) {
        for (int heap = 0; heap < HEAPS; ++heap)
                memory_merge_free_spaces(heap);
}

void free_pages(const void *virt, size_t pages) {
        u64 address = (u64)virt & ~(u64)(PAGE_SIZE - 1);

        while (pages) {
                if (!unmap_page((void *)address))
                        return;

                --pages;
                if (pages && address > ~(u64)0 - PAGE_SIZE)
                        return;

                address += PAGE_SIZE;
        }
}

void init_malloc() {
	freespace[0][0].addr = kernel_heap;
	freespace[0][0].size = kernel_stack - kernel_heap;
	freespace[1][0].addr = userspace_heap;
	freespace[1][0].size = userspace_stack - userspace_heap;
}

bool init_paging(const tosaithe_loader_data *loader_data);

bool init_memory(const tosaithe_loader_data *loader_data) {
	if (!init_paging(loader_data))
		return false;
	init_malloc();
	return true;
}

#endif
