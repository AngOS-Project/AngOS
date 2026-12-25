#ifndef MEMORY_H
#define MEMORY_H
#include <types.h>
#include <tosaithe.h>

#define PAGE_SIZE 4096

typedef struct {
	void *addr;
	size_t blocks;
} memory_t;

typedef struct {
	u32 type;
	u32 pad;
	void *physaddr;
	void *virtaddr;
	u64 pages;
	u64 attr;
} memmap_t;

typedef struct {
	void *addr;
	size_t blocks;
} section;

typedef struct {
    u64 total_pages;
    u64 free_pages;
    u64 allocated_pages;
    u64 managed_regions;
    u64 free_regions;
} physical_memory_stats;

bool init_memory(const tosaithe_loader_data *loader_data);
bool phys_memory_get_stats(physical_memory_stats *stats);
bool map_page(void *phys, void *virt);
bool map_user_page(void *phys, void *virt);
bool unmap_page(void *virt);
void *find_physaddr(void *virt);
void *phys_page_alloc(void);
void *phys_page_alloc_below(u64 address_limit);
void phys_page_free(void *addr);

void phys_memory_init(const tosaithe_loader_data *loader_data);
void init_malloc(void);
u64 phys_memory_total_pages(void);
u64 phys_memory_free_pages(void);

#endif
