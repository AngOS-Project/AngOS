#include "paging.h"

#if !defined(__i386__)
#error "The x86 paging backend requires 32-bit x86"
#endif

#include <types.h>
#include <stdlib.h>
#include <string.h>
#include <memory.h>

#define X86_PAGE_SIZE 4096U
#define X86_PAGE_MASK 0xFFFFF000U
#define X86_PAGE_PRESENT 0x001U
#define X86_PAGE_WRITE 0x002U
#define X86_PAGE_LARGE 0x080U
#define X86_PAGE_GLOBAL 0x100U
#define X86_LARGE_PAGE_PAT 0x1000U
#define X86_PAGE_TABLE_FLAGS 0x07FU
#define X86_LARGE_PAGE_SIZE 0x400000U
#define X86_LARGE_PAGE_MASK 0xFFC00000U
#define X86_PHYSICAL_LIMIT 0x100000000ULL
#define X86_DIRECT_MAP_BASE PHYS_DIRECT_MAP_BASE
#define X86_DIRECT_MAP_LIMIT PHYS_DIRECT_MAP_LIMIT
#define X86_DIRECT_MAP_PAGES (X86_DIRECT_MAP_LIMIT / X86_LARGE_PAGE_SIZE)
#define X86_KERNEL_PDE_BASE 768U

typedef struct {
    u32 entries[1024];
} x86_page_table;

static u32 *page_directory;
static u32 *active_directory;
static bool paging_ready;
static bool paging_active;

extern bool x86_load_page_directory(u32 *directory);

static bool x86_paging_supported(void) {
    u32 a, b, c, d;
    __asm__ volatile(
        "cpuid"
        : "=a"(a), "=b"(b), "=c"(c), "=d"(d)
        : "a"(0U), "c"(0U)
    );
    if (a < 1U)
        return false;

    __asm__ volatile(
        "cpuid"
        : "=a"(a), "=b"(b), "=c"(c), "=d"(d)
        : "a"(1U), "c"(0U)
    );
    (void)a;
    (void)b;
    (void)c;
    return (d & (1U << 3)) != 0;
}

static bool x86_paging_mode_supported(void) {
    u32 cr4;
    __asm__ volatile("mov %%cr4, %0" : "=r"(cr4));
    return (cr4 & (1U << 5)) == 0;
}

static bool address_valid(u64 address) {
    return address < X86_PHYSICAL_LIMIT;
}

static x86_page_table *allocate_table(void) {
    void *physical = phys_page_alloc_below(X86_DIRECT_MAP_LIMIT);
    if (!physical)
        return 0;
    if ((u64)physical & (X86_PAGE_SIZE - 1U)) {
        phys_page_free(physical);
        return 0;
    }
    x86_page_table *table = (x86_page_table *)phys_to_virt(physical);
    memset(table, 0, X86_PAGE_SIZE);
    return table;
}

static x86_page_table *split_directory_large_page(u32 *directory, u32 directory_index) {
    u32 entry = directory[directory_index];
    if (!(entry & X86_PAGE_PRESENT))
        return 0;
    if (!(entry & X86_PAGE_LARGE))
        return (x86_page_table *)phys_to_virt((void *)(uintptr_t)(entry & X86_PAGE_MASK));

    x86_page_table *table = allocate_table();
    if (!table)
        return 0;

    u32 base = entry & X86_LARGE_PAGE_MASK;
    u32 flags = entry & (X86_PAGE_TABLE_FLAGS | X86_PAGE_GLOBAL);
    if (entry & X86_LARGE_PAGE_PAT)
        flags |= X86_PAGE_LARGE;
    for (u32 i = 0; i < 1024; ++i)
        table->entries[i] = (base + i * X86_PAGE_SIZE) | flags;

    directory[directory_index] =
        (u32)(uintptr_t)virt_to_phys((void *)table) | (entry & 0x007U);
    if (paging_active && directory == active_directory) {
        void *address = (void *)(uintptr_t)(directory_index << 22);
        __asm__ volatile("invlpg (%0)" :: "r"(address) : "memory");
    }
    return table;
}

static x86_page_table *split_large_page(u32 directory_index) {
    return split_directory_large_page(page_directory, directory_index);
}

x86_address_space *x86_address_space_create(void) {
    if (!paging_ready)
        return 0;

    x86_page_table *directory = allocate_table();
    if (!directory)
        return 0;

    /*
     * The entire upper half is kernel space. Share those supervisor mappings
     * so kernel mapping changes remain visible in every process directory.
     * The lower half stays empty until user pages are explicitly installed.
     */
    for (u32 i = X86_KERNEL_PDE_BASE; i < 1024; ++i)
        directory->entries[i] = page_directory[i] & ~0x004U;

    return (x86_address_space *)directory;
}

void x86_address_space_destroy(x86_address_space *space) {
    if (!space || (void *)space == (void *)page_directory ||
        (void *)space == (void *)active_directory)
        return;

    x86_page_table *directory = (x86_page_table *)space;
    for (u32 i = 0; i < X86_KERNEL_PDE_BASE; ++i) {
        u32 entry = directory->entries[i];
        if (!(entry & X86_PAGE_PRESENT) || (entry & X86_PAGE_LARGE))
            continue;

        void *table_physical = (void *)(uintptr_t)(entry & X86_PAGE_MASK);
        x86_page_table *table = (x86_page_table *)phys_to_virt(table_physical);
        for (u32 j = 0; j < 1024; ++j) {
            u32 page = table->entries[j];
            if (page & X86_PAGE_PRESENT)
                phys_page_free((void *)(uintptr_t)(page & X86_PAGE_MASK));
        }
        phys_page_free(table_physical);
    }
    phys_page_free(virt_to_phys(directory));
}


bool x86_address_space_activate(x86_address_space *space) {
    if (!paging_ready)
        return false;
    u32 *directory = space ? (u32 *)space : page_directory;
    if (!directory || !x86_load_page_directory((u32 *)virt_to_phys(directory)))
        return false;
    active_directory = directory;
    return true;
}

bool x86_address_space_map_user_page_flags(x86_address_space *space,
                                           void *physical,
                                           void *virtual_address,
                                           bool writable) {
    if (!paging_ready || !space || (u32 *)space == page_directory ||
        !physical || !virtual_address)
        return false;
    u64 physical_address = (u64)(uintptr_t)physical;
    u64 virtual_page = (u64)(uintptr_t)virtual_address;
    if (!address_valid(physical_address) ||
        physical_address >= X86_DIRECT_MAP_LIMIT ||
        !address_valid(virtual_page) || physical_address == 0 ||
        virtual_page < 0x10000U || virtual_page >= 0xC0000000U ||
        (physical_address & (X86_PAGE_SIZE - 1U)) ||
        (virtual_page & (X86_PAGE_SIZE - 1U)))
        return false;

    u32 *directory = (u32 *)space;
    u32 directory_index = (u32)(virtual_page >> 22);
    u32 table_index = (u32)((virtual_page >> 12) & 0x3FFU);
    x86_page_table *table =
        split_directory_large_page(directory, directory_index);
    if (!table && !(directory[directory_index] & X86_PAGE_PRESENT)) {
        table = allocate_table();
        if (!table)
            return false;
        directory[directory_index] = (u32)(uintptr_t)virt_to_phys((void *)table) |
                                     X86_PAGE_PRESENT | X86_PAGE_WRITE;
    }
    if (!table || (table->entries[table_index] & X86_PAGE_PRESENT))
        return false;

    directory[directory_index] |= 0x004U | X86_PAGE_WRITE;
    table->entries[table_index] = (u32)physical_address |
                                  X86_PAGE_PRESENT | 0x004U |
                                  (writable ? X86_PAGE_WRITE : 0);
    if (paging_active && directory == active_directory)
        __asm__ volatile("invlpg (%0)" :: "r"(virtual_address) : "memory");
    return true;
}

bool x86_address_space_map_user_page(x86_address_space *space,
                                     void *physical,
                                     void *virtual_address) {
    return x86_address_space_map_user_page_flags(
        space, physical, virtual_address, true);
}

static void discard_page_directory(void) {
    if (!page_directory || paging_active)
        return;

    for (u32 i = 0; i < 1024; ++i) {
        u32 entry = page_directory[i];
        if ((entry & X86_PAGE_PRESENT) && !(entry & X86_PAGE_LARGE))
            phys_page_free((void *)(uintptr_t)(entry & X86_PAGE_MASK));
    }

    phys_page_free(virt_to_phys(page_directory));
    page_directory = 0;
    active_directory = 0;
    paging_ready = false;
    phys_memory_set_direct_map(false);
}

static bool map_page_internal(u64 physical, u64 virtual_address, bool user) {
    if (!paging_ready || !address_valid(physical) ||
        !address_valid(virtual_address) ||
        virtual_address >= X86_DIRECT_MAP_BASE ||
        (physical & (X86_PAGE_SIZE - 1U)) ||
        (virtual_address & (X86_PAGE_SIZE - 1U)))
        return false;

    u32 directory_index = (u32)(virtual_address >> 22);
    u32 table_index = (u32)((virtual_address >> 12) & 0x3FFU);
    x86_page_table *table = split_large_page(directory_index);
    if (!table && !(page_directory[directory_index] & X86_PAGE_PRESENT)) {
        table = allocate_table();
        if (!table)
            return false;
        page_directory[directory_index] =
            (u32)(uintptr_t)virt_to_phys((void *)table) | X86_PAGE_PRESENT | X86_PAGE_WRITE |
            (user ? 0x004U : 0);
    }
    if (!table)
        return false;

    if (user)
        page_directory[directory_index] |= 0x004U;

    table->entries[table_index] =
        (u32)physical | X86_PAGE_PRESENT | X86_PAGE_WRITE |
        (user ? 0x004U : 0);
    if (paging_active)
        __asm__ volatile("invlpg (%0)" :: "r"((void *)(uintptr_t)virtual_address) : "memory");
    return true;
}
bool x86_paging_map_page(void *physical, void *virtual_address) {
    return map_page_internal((u64)(uintptr_t)physical,
                             (u64)(uintptr_t)virtual_address, false);
}

bool x86_paging_map_user_page(void *physical, void *virtual_address)
{
    return map_page_internal((u64)(uintptr_t)physical,
                             (u64)(uintptr_t)virtual_address, true);
}

void *x86_paging_find_physaddr(const void *virtual_address) {
    u64 address = (u64)(uintptr_t)virtual_address;
    if (!paging_ready || !address_valid(address))
        return 0;

    u32 *directory = active_directory ? active_directory : page_directory;
    u32 directory_index = (u32)(address >> 22);
    u32 entry = directory[directory_index];
    if (!(entry & X86_PAGE_PRESENT))
        return 0;

    if (entry & X86_PAGE_LARGE)
        return (void *)(uintptr_t)((entry & X86_LARGE_PAGE_MASK) |
                                   (address & (X86_LARGE_PAGE_SIZE - 1U)));

    x86_page_table *table =
        (x86_page_table *)phys_to_virt((void *)(uintptr_t)(entry & X86_PAGE_MASK));
    u32 page_entry = table->entries[(address >> 12) & 0x3FFU];
    if (!(page_entry & X86_PAGE_PRESENT))
        return 0;

    return (void *)(uintptr_t)((page_entry & X86_PAGE_MASK) |
                               (address & (X86_PAGE_SIZE - 1U)));
}

bool x86_paging_unmap_page(void *virtual_address) {
    u64 address = (u64)(uintptr_t)virtual_address;
    if (!paging_ready || !address_valid(address) ||
        address >= X86_DIRECT_MAP_BASE ||
        (address & (X86_PAGE_SIZE - 1U)))
        return false;

    u32 directory_index = (u32)(address >> 22);
    u32 entry = page_directory[directory_index];
    if (!(entry & X86_PAGE_PRESENT))
        return false;

    u32 table_index = (u32)((address >> 12) & 0x3FFU);
    if (!(entry & X86_PAGE_LARGE)) {
        x86_page_table *existing =
            (x86_page_table *)phys_to_virt((void *)(uintptr_t)(entry & X86_PAGE_MASK));
        if (!(existing->entries[table_index] & X86_PAGE_PRESENT))
            return false;
    }

    x86_page_table *table = split_large_page(directory_index);
    if (!table)
        return false;

    table->entries[table_index] = 0;
    if (paging_active)
        __asm__ volatile("invlpg (%0)" :: "r"(virtual_address) : "memory");
    return true;
}

bool x86_paging_init(const tosaithe_loader_data *loader_data) {
    if (paging_ready || !x86_paging_supported() ||
        !x86_paging_mode_supported() || !loader_data ||
        !loader_data->kern_map || !loader_data->kern_map_entries)
        return false;

    void *directory = phys_page_alloc_below(X86_DIRECT_MAP_LIMIT);
    if (!directory)
        return false;
    if ((u64)directory & (X86_PAGE_SIZE - 1U)) {
        phys_page_free(directory);
        return false;
    }

    page_directory = directory;
    memset(page_directory, 0, X86_PAGE_SIZE);

    for (u32 i = 0; i < 1024; ++i)
        page_directory[i] = (i << 22) | X86_PAGE_PRESENT |
                            X86_PAGE_WRITE | X86_PAGE_LARGE;

    paging_ready = true;

    for (u32 i = 0; i < loader_data->kern_map_entries; ++i) {
        const tsbp_kernel_mapping *mapping = &loader_data->kern_map[i];
        u64 physical = (u64)mapping->base_phys;
        u64 virtual_address = (u64)mapping->base_virt;
        u64 length = (u64)mapping->length;
        if (!length || physical >= X86_PHYSICAL_LIMIT ||
            virtual_address >= X86_PHYSICAL_LIMIT ||
            length > X86_PHYSICAL_LIMIT - physical ||
            length > X86_PHYSICAL_LIMIT - virtual_address) {
            discard_page_directory();
            return false;
        }
        if (virtual_address < X86_PHYSICAL_LIMIT &&
            virtual_address + length > X86_DIRECT_MAP_BASE) {
            discard_page_directory();
            return false;
        }

        u64 offset = physical & (X86_PAGE_SIZE - 1U);
        if ((virtual_address & (X86_PAGE_SIZE - 1U)) != offset) {
            discard_page_directory();
            return false;
        }

        if (physical < offset || virtual_address < offset) {
            discard_page_directory();
            return false;
        }

        u64 span = (length + offset + X86_PAGE_SIZE - 1U) &
                   ~(u64)(X86_PAGE_SIZE - 1U);
        physical -= offset;
        virtual_address -= offset;
        for (u64 page = 0; page < span; page += X86_PAGE_SIZE) {
            u64 current_virtual = virtual_address + page;
            u64 current_physical = physical + page;
            if (current_virtual != current_physical &&
                !map_page_internal(current_physical, current_virtual, false)) {
                discard_page_directory();
                return false;
            }
        }
    }

    /*
     * Split every upper-half kernel PDE before address spaces are created.
     * Their page tables are then shared, so later kernel mappings propagate.
     */
    for (u32 i = X86_KERNEL_PDE_BASE;
         i < (X86_DIRECT_MAP_BASE / X86_LARGE_PAGE_SIZE); ++i) {
        if (!split_large_page(i)) {
            discard_page_directory();
            return false;
        }
    }

    for (u32 i = 0; i < X86_DIRECT_MAP_PAGES; ++i) {
        u32 index = (u32)(X86_DIRECT_MAP_BASE / X86_LARGE_PAGE_SIZE) + i;
        u32 identity_entry = (index << 22) | X86_PAGE_PRESENT |
                             X86_PAGE_WRITE | X86_PAGE_LARGE;
        if (page_directory[index] != identity_entry) {
            discard_page_directory();
            return false;
        }
        page_directory[index] = (i * X86_LARGE_PAGE_SIZE) |
                                X86_PAGE_PRESENT | X86_PAGE_WRITE |
                                X86_PAGE_LARGE;
    }

    /* Switch while the directory remains reachable through its bootstrap identity mapping. */
    if (!x86_load_page_directory((u32 *)directory)) {
        discard_page_directory();
        return false;
    }

    phys_memory_set_direct_map(true);
    page_directory = (u32 *)phys_to_virt(directory);
    paging_active = true;
    active_directory = page_directory;
    return true;
}

bool map_page(void *physical, void *virtual_address)
{
    return x86_paging_map_page(physical, virtual_address);
}

bool map_user_page(void *physical, void *virtual_address)
{
    return x86_paging_map_user_page(physical, virtual_address);
}

bool unmap_page(void *virtual_address)
{
    return x86_paging_unmap_page(virtual_address);
}

void *find_physaddr(void *virtual_address)
{
    return x86_paging_find_physaddr(virtual_address);
}
