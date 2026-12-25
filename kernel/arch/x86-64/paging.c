#include <stdlib.h>
#include <string.h>
#include <globals.h>
#include <memory/paging.h>

struct table pml4;
static bool nx_enabled;
static struct table *active_root = &pml4;


bool paging_enable_nx(void) {
        u32 a, b, c, d;
        __asm__ volatile("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "a"(0x80000000U), "c"(0));
        if (a < 0x80000001U)
                return false;
        __asm__ volatile("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "a"(0x80000001U), "c"(0));
        if (!(d & (1U << 20)))
                return false;
        u32 lo, hi;
        __asm__ volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(0xC0000080U));
        lo |= 1U << 11;
        __asm__ volatile("wrmsr" :: "a"(lo), "d"(hi), "c"(0xC0000080U) : "memory");
        nx_enabled = true;
        return true;
}

#define PAGE_2M   0x200000ULL
#define FIRST_4GB 0x100000000ULL
#define USER_ADDRESS_LIMIT 0x0000800000000000ULL

static bool user_slot(u64 address);

static bool paging_canonical(u64 address) {
        u64 upper = address >> 48;
        return ((address >> 47) & 1U)
                ? upper == 0xFFFFU
                : upper == 0;
}

static struct table *new_table(void) {
        void *page = phys_page_alloc_below(FIRST_4GB);

        if (!page)
                return 0;

        memset(page, 0, PAGE_SIZE);
        return (struct table *)page;
}

static struct table *get_pdpt(struct table *root, u64 pml4_idx, bool user) {
        if (!(root->entry[pml4_idx] & FLAG_PRESENT)) {
                struct table *pdpt = new_table();

                if (!pdpt)
                        return 0;

                root->entry[pml4_idx] =
                        ((u64)pdpt & ADDR_MASK) |
                        KERNEL_PAGE_FLAGS |
                        (user ? FLAG_US : 0);
        } else {
                if (user)
                        root->entry[pml4_idx] |= FLAG_US;
        }

        return (struct table *)(root->entry[pml4_idx] & ADDR_MASK);
}

static struct table *get_pd(struct table *pdpt, u64 pdpt_idx, bool user) {
        if (!(pdpt->entry[pdpt_idx] & FLAG_PRESENT)) {
                struct table *pd = new_table();

                if (!pd)
                        return 0;

                pdpt->entry[pdpt_idx] =
                        ((u64)pd & ADDR_MASK) |
                        KERNEL_PAGE_FLAGS |
                        (user ? FLAG_US : 0);
        } else {
                if (pdpt->entry[pdpt_idx] & FLAG_PS)
                        return 0;
                if (user)
                        pdpt->entry[pdpt_idx] |= FLAG_US;
        }

        return (struct table *)(pdpt->entry[pdpt_idx] & ADDR_MASK);
}

bool map_2mb_page(void *phys, void *virt) {
        u64 p = (u64)phys;
        u64 v = (u64)virt;

        if ((p & (PAGE_2M - 1)) || (v & (PAGE_2M - 1)))
                return false;

        unsigned pml4_idx = (v >> 39) & 0x1FF;
        unsigned pdpt_idx = (v >> 30) & 0x1FF;
        unsigned pd_idx   = (v >> 21) & 0x1FF;

        if (!paging_canonical(v) || (p & ~ADDR_MASK))
                return false;

        if (active_root != &pml4)
                return false;
        struct table *pdpt = get_pdpt(&pml4, pml4_idx, false);
        if (!pdpt)
                return false;

        struct table *pd = get_pd(pdpt, pdpt_idx, false);
        if (!pd || (pd->entry[pd_idx] & FLAG_PRESENT))
                return false;

        pd->entry[pd_idx] =
                (p & ADDR_MASK) | KERNEL_PAGE_FLAGS | FLAG_PS;
        return true;
}

bool map_page_flags(void *phys, void *virt, u64 flags) {
        u64 p = (u64)phys;
        u64 v = (u64)virt;
        u64 allowed = FLAG_PRESENT | FLAG_RW | FLAG_US | FLAG_NX;

        if ((p & (PAGE_SIZE - 1)) ||
            (v & (PAGE_SIZE - 1)) ||
            (p & ~ADDR_MASK) ||
            !paging_canonical(v) ||
            !(flags & FLAG_PRESENT) ||
            (flags & ~allowed) ||
            ((flags & FLAG_NX) && !nx_enabled))
                return false;

        bool user = (flags & FLAG_US) != 0;
        if ((!user && user_slot(v)) ||
            (user && (active_root == &pml4 || v < 0x10000ULL ||
                      v >= USER_ADDRESS_LIMIT || !user_slot(v) ||
                      ((flags & FLAG_RW) && !(flags & FLAG_NX)))))
                return false;

        unsigned pml4_idx = (v >> 39) & 0x1FF;
        unsigned pdpt_idx = (v >> 30) & 0x1FF;
        unsigned pd_idx = (v >> 21) & 0x1FF;
        unsigned pt_idx = (v >> 12) & 0x1FF;

        struct table *target_root = user ? active_root : &pml4;
        struct table *pdpt = get_pdpt(target_root, pml4_idx, user);
        if (!pdpt)
                return false;

        struct table *pd = get_pd(pdpt, pdpt_idx, user);
        if (!pd || (pd->entry[pd_idx] & FLAG_PS))
                return false;

        struct table *pt;
        if (!(pd->entry[pd_idx] & FLAG_PRESENT)) {
                pt = new_table();
                if (!pt)
                        return false;

                pd->entry[pd_idx] =
                        ((u64)pt & ADDR_MASK) |
                        KERNEL_PAGE_FLAGS |
                        (user ? FLAG_US : 0);
        } else {
                pt = (struct table *)(pd->entry[pd_idx] & ADDR_MASK);
                if (user)
                        pd->entry[pd_idx] |= FLAG_US;
        }

        if (pt->entry[pt_idx] & FLAG_PRESENT)
                return false;

        pt->entry[pt_idx] = (p & ADDR_MASK) | flags;
        if (!user && active_root != &pml4) {
                active_root->entry[pml4_idx] = pml4.entry[pml4_idx];
                __asm__ volatile("invlpg (%0)" :: "r"(virt) : "memory");
        }
        return true;
}

bool map_page(void *phys, void *virt) {
        return map_page_flags(phys, virt, KERNEL_PAGE_FLAGS);
}

bool map_user_page(void *phys, void *virt) {
        if (!nx_enabled)
                return false;
        return map_page_flags(phys, virt, USER_PAGE_FLAGS | FLAG_NX);
}

bool map_user_code_page(void *phys, void *virt) {
        return nx_enabled && map_page_flags(phys, virt, FLAG_PRESENT | FLAG_US);
}

void *find_physaddr(void *virt) {
        u64 v = (u64)virt;
        if (!paging_canonical(v))
                return 0;

        unsigned pml4_idx = (v >> 39) & 0x1FF;
        unsigned pdpt_idx = (v >> 30) & 0x1FF;
        unsigned pd_idx   = (v >> 21) & 0x1FF;
        unsigned pt_idx   = (v >> 12) & 0x1FF;

        if (!(active_root->entry[pml4_idx] & FLAG_PRESENT))
                return 0;

        struct table *pdpt =
                (struct table *)(active_root->entry[pml4_idx] & ADDR_MASK);

        if (!(pdpt->entry[pdpt_idx] & FLAG_PRESENT) ||
            (pdpt->entry[pdpt_idx] & FLAG_PS))
                return 0;

        struct table *pd =
                (struct table *)(pdpt->entry[pdpt_idx] & ADDR_MASK);

        if (!(pd->entry[pd_idx] & FLAG_PRESENT))
                return 0;

        if (pd->entry[pd_idx] & FLAG_PS) {
                u64 base = pd->entry[pd_idx] & ADDR_MASK;

                return (void *)(base + (v & (PAGE_2M - 1)));
        }

        struct table *pt =
                (struct table *)(pd->entry[pd_idx] & ADDR_MASK);

        if (!(pt->entry[pt_idx] & FLAG_PRESENT))
                return 0;

        return (void *)(
                (pt->entry[pt_idx] & ADDR_MASK) +
                (v & (PAGE_SIZE - 1))
        );
}

bool paging_query_user(void *virt, bool writable) {
        u64 v = (u64)virt;
        if (v < 0x10000ULL || v >= USER_ADDRESS_LIMIT || !user_slot(v))
                return false;

        u64 required = FLAG_PRESENT | FLAG_US | (writable ? FLAG_RW : 0);
        u64 entry = active_root->entry[(v >> 39) & 0x1FF];
        if ((entry & required) != required)
                return false;
        struct table *pdpt = (struct table *)(entry & ADDR_MASK);
        entry = pdpt->entry[(v >> 30) & 0x1FF];
        if ((entry & required) != required || (entry & FLAG_PS))
                return false;
        struct table *pd = (struct table *)(entry & ADDR_MASK);
        entry = pd->entry[(v >> 21) & 0x1FF];
        if ((entry & required) != required)
                return false;
        if (entry & FLAG_PS)
                return true;
        struct table *pt = (struct table *)(entry & ADDR_MASK);
        entry = pt->entry[(v >> 12) & 0x1FF];
        return (entry & required) == required;
}

#define USER_FIRST_SLOT 2U
#define USER_LAST_SLOT 256U

static bool user_slot(u64 address) {
        u64 slot = (address >> 39) & 511;
        return slot >= USER_FIRST_SLOT && slot < USER_LAST_SLOT;
}

static void release_user_tree(struct table *table, unsigned level) {
        for (unsigned i = 0; i < 512; ++i) {
                u64 entry = table->entry[i];
                if (!(entry & FLAG_PRESENT))
                        continue;
                if (level == 1 || (entry & FLAG_PS)) {
                        phys_page_free((void *)(entry & ADDR_MASK));
                } else {
                        release_user_tree((struct table *)(entry & ADDR_MASK), level - 1);
                }
        }
        phys_page_free(table);
}

struct table *paging_kernel_address_space(void) {
        return &pml4;
}

struct table *paging_active_address_space(void) {
        return active_root;
}

struct table *paging_create_address_space(void) {
        if (active_root != &pml4)
                return 0;
        struct table *root = new_table();
        if (!root)
                return 0;
        for (unsigned i = 0; i < 512; ++i)
                if (i < USER_FIRST_SLOT || i >= USER_LAST_SLOT)
                        root->entry[i] = pml4.entry[i];
        return root;
}

bool paging_destroy_address_space(struct table *root) {
        if (!root || root == &pml4 || root == active_root)
                return false;
        for (unsigned i = USER_FIRST_SLOT; i < USER_LAST_SLOT; ++i) {
                u64 entry = root->entry[i];
                if (entry & FLAG_PRESENT)
                        release_user_tree((struct table *)(entry & ADDR_MASK), 3);
        }
        phys_page_free(root);
        return true;
}

bool paging_query_user_code(void *virt) {
        u64 v = (u64)virt;
        if (!nx_enabled || !paging_query_user(virt, false))
                return false;
        u64 entry = active_root->entry[(v >> 39) & 0x1FF];
        if (entry & FLAG_NX)
                return false;
        struct table *pdpt = (struct table *)(entry & ADDR_MASK);
        entry = pdpt->entry[(v >> 30) & 0x1FF];
        if (entry & FLAG_NX)
                return false;
        struct table *pd = (struct table *)(entry & ADDR_MASK);
        entry = pd->entry[(v >> 21) & 0x1FF];
        if (entry & FLAG_NX)
                return false;
        if (entry & FLAG_PS)
                return !(entry & FLAG_RW);
        struct table *pt = (struct table *)(entry & ADDR_MASK);
        entry = pt->entry[(v >> 12) & 0x1FF];
        return !(entry & (FLAG_NX | FLAG_RW));
}

static bool table_empty(const struct table *table) {
        for (unsigned i = 0; i < 512; ++i)
                if (table->entry[i] & FLAG_PRESENT)
                        return false;
        return true;
}

bool unmap_page(void *virt) {
        u64 v = (u64)virt;
        if (!paging_canonical(v))
                return false;

        bool user = user_slot(v);
        if (user && active_root == &pml4)
                return false;

        struct table *root = user ? active_root : &pml4;
        unsigned pml4_idx = (v >> 39) & 0x1FF;
        unsigned pdpt_idx = (v >> 30) & 0x1FF;
        unsigned pd_idx = (v >> 21) & 0x1FF;
        unsigned pt_idx = (v >> 12) & 0x1FF;

        if (!(root->entry[pml4_idx] & FLAG_PRESENT))
                return false;

        struct table *pdpt = (struct table *)(root->entry[pml4_idx] & ADDR_MASK);
        if (!(pdpt->entry[pdpt_idx] & FLAG_PRESENT) ||
            (pdpt->entry[pdpt_idx] & FLAG_PS))
                return false;

        struct table *pd = (struct table *)(pdpt->entry[pdpt_idx] & ADDR_MASK);
        if (!(pd->entry[pd_idx] & FLAG_PRESENT) || (pd->entry[pd_idx] & FLAG_PS))
                return false;

        struct table *pt = (struct table *)(pd->entry[pd_idx] & ADDR_MASK);
        if (!(pt->entry[pt_idx] & FLAG_PRESENT))
                return false;

        pt->entry[pt_idx] = 0;
        if (table_empty(pt)) {
                pd->entry[pd_idx] = 0;
                phys_page_free(pt);
                if (table_empty(pd)) {
                        pdpt->entry[pdpt_idx] = 0;
                        phys_page_free(pd);
                        if (table_empty(pdpt)) {
                                root->entry[pml4_idx] = 0;
                                phys_page_free(pdpt);
                        }
                }
        }
        if (!user && active_root != &pml4)
                active_root->entry[pml4_idx] = pml4.entry[pml4_idx];
        __asm__ volatile("invlpg (%0)" :: "r"(virt) : "memory");
        return true;
}

bool paging_activate_address_space(struct table *root) {
        u64 address = (u64)root;
        if (!address || (address & (PAGE_SIZE - 1)))
                return false;
        void *physical = find_physaddr(root);
        if (!physical || ((u64)physical & (PAGE_SIZE - 1)) ||
            ((u64)physical & ~ADDR_MASK))
                return false;
        if (root != &pml4) {
                for (unsigned i = 0; i < 512; ++i)
                        if (i < USER_FIRST_SLOT || i >= USER_LAST_SLOT)
                                root->entry[i] = pml4.entry[i];
        }
        active_root = root;
        load_pml4((struct table *)physical);
        return true;
}

bool init_paging(const tosaithe_loader_data *loader_data) {
        active_root = &pml4;
        if (!loader_data || !loader_data->kern_map || !loader_data->kern_map_entries)
                return false;

        memset(&pml4, 0, sizeof(pml4));

        for (u64 addr = 0;
             addr < FIRST_4GB;
             addr += PAGE_2M) {
                if (!map_2mb_page((void *)addr, (void *)addr))
                        return false;
        }

        for (u32 i = 0; i < loader_data->kern_map_entries; ++i) {
                const tsbp_kernel_mapping *mapping = &loader_data->kern_map[i];
                u64 phys = mapping->base_phys;
                u64 virt = mapping->base_virt;
                u64 length = mapping->length;
                u64 offset = virt & (PAGE_SIZE - 1);

                if (!length || (phys & (PAGE_SIZE - 1)) != offset ||
                    length > ~(u64)0 - offset - (PAGE_SIZE - 1))
                        return false;

                u64 span = (length + offset + PAGE_SIZE - 1) &
                        ~(u64)(PAGE_SIZE - 1);
                phys -= offset;
                virt -= offset;

                if (span - 1 > ~(u64)0 - phys ||
                    span - 1 > ~(u64)0 - virt)
                        return false;

                for (u64 page = 0; page < span; page += PAGE_SIZE) {
                        void *v = (void *)(virt + page);
                        void *p = (void *)(phys + page);
                        void *existing = find_physaddr(v);

                        if ((u64)v < FIRST_4GB) {
                                if ((u64)p != (u64)v)
                                        return false;
                        } else if (existing) {
                                if (existing != p)
                                        return false;
                        } else if (!map_page(p, v)) {
                                return false;
                        }
                }
        }

        u64 stack;
        __asm__ volatile("mov %%rsp, %0" : "=r"(stack));
        if (!find_physaddr((void *)&pml4) ||
            !find_physaddr((void *)&init_paging) ||
            !find_physaddr((void *)stack))
                return false;

        if (fb_addr && fb_size) {
                u64 address = (u64)fb_addr;
                u64 page_offset = address & (PAGE_SIZE - 1);
                u64 fb_phys = address - page_offset;
                u64 fb_virt = 0x8000000000ULL;

                if (fb_size > ~(u64)0 - page_offset - (PAGE_SIZE - 1))
                        return false;

                u64 span = (fb_size + page_offset + PAGE_SIZE - 1) &
                        ~(u64)(PAGE_SIZE - 1);

                if (!span || span - 1 > ~(u64)0 - fb_phys)
                        return false;

                for (u64 offset = 0; offset < span; offset += PAGE_SIZE) {
                        if (!map_page(
                                (void *)(fb_phys + offset),
                                (void *)(fb_virt + offset)
                        ))
                                return false;
                }

                fb_addr = (void *)(fb_virt + page_offset);
        }

        void *pml4_phys = find_physaddr(&pml4);

        if (!pml4_phys)
                return false;

        active_root = &pml4;
        load_pml4((struct table *)pml4_phys);
        return true;
}
