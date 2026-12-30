#ifndef ANGOS_ARCH_X86_PAGING_H
#define ANGOS_ARCH_X86_PAGING_H

#include <types.h>
#include <tosaithe.h>

typedef struct x86_address_space x86_address_space;

x86_address_space *x86_address_space_create(void);
void x86_address_space_destroy(x86_address_space *space);
bool x86_address_space_activate(x86_address_space *space);
/* Address spaces own mapped user frames; destroy releases them. */
bool x86_address_space_map_user_page(x86_address_space *space, void *physical, void *virtual_address);
bool x86_address_space_map_user_page_flags(x86_address_space *space, void *physical, void *virtual_address, bool writable);

bool x86_paging_init(const tosaithe_loader_data *loader_data);
bool x86_paging_map_page(void *physical, void *virtual_address);
bool x86_paging_map_user_page(void *physical, void *virtual_address);
void *x86_paging_find_physaddr(const void *virtual_address);
bool x86_paging_unmap_page(void *virtual_address);

#endif
