#ifndef ANGOS_ARCH_X86_PAGING_H
#define ANGOS_ARCH_X86_PAGING_H

#include <types.h>
#include <tosaithe.h>

bool x86_paging_init(const tosaithe_loader_data *loader_data);
bool x86_paging_map_page(void *physical, void *virtual_address);
bool x86_paging_map_user_page(void *physical, void *virtual_address);
void *x86_paging_find_physaddr(const void *virtual_address);
bool x86_paging_unmap_page(void *virtual_address);

#endif
