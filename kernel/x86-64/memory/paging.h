#ifndef PAGING_H
#define PAGING_H

#include <types.h>
#include <memory.h>
#include <globals.h>

#define FLAG_PRESENT (1ULL << 0)
#define FLAG_RW      (1ULL << 1)
#define FLAG_US      (1ULL << 2)
#define FLAG_PS      (1ULL << 7)
#define FLAG_NX      (1ULL << 63)

#define KERNEL_PAGE_FLAGS (FLAG_PRESENT | FLAG_RW)
#define USER_PAGE_FLAGS (FLAG_PRESENT | FLAG_RW | FLAG_US)
#define ADDR_MASK    0x000FFFFFFFFFF000ULL

bool map_page(void *phys, void *virt);
bool map_page_flags(void *phys, void *virt, u64 flags);
bool paging_query_user_code(void *virt);
bool paging_query_user(void *virt, bool writable);
bool paging_enable_nx(void);
struct table *paging_kernel_address_space(void);
struct table *paging_active_address_space(void);
struct table *paging_create_address_space(void);
bool paging_activate_address_space(struct table *root);
bool paging_destroy_address_space(struct table *root);
bool map_user_code_page(void *phys, void *virt);
bool map_user_page(void *phys, void *virt);
bool map_2mb_page(void *phys, void *virt);
void *find_physaddr(void *virt);
bool unmap_page(void *virt);
bool init_paging(const tosaithe_loader_data *loader_data);

extern void load_pml4(struct table *pml4);

#endif
