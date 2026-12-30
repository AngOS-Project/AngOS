#include <memory.h>
#include <tosaithe.h>

void diagnostics_log(const char *message) {
    (void)message;
}

static bool equal(u64 left, u64 right) {
    return left == right;
}

int main(void) {
    tsbp_mmap_entry entries[] = {
        {0x1000U, 0x2000U, TSBP_MMAP_USABLE, 0},
        {0x3000U, 0x2000U, TSBP_MMAP_USABLE, 0},
        {0x8000U, 0x1000U, TSBP_MMAP_USABLE, 0},
        {0xA000U, 0x1000U, TSBP_MMAP_RESERVED, 0},
        {~(uintptr_t)0 - 0xFFFU, 0x3000U, TSBP_MMAP_USABLE, 0}
    };

    tosaithe_loader_data loader = {0};
    loader.memmap = entries;
    loader.memmap_entries = sizeof(entries) / sizeof(entries[0]);

    physical_memory_stats stats;
    phys_memory_init(&loader);

    if (!phys_memory_get_stats(&stats) ||
        !equal(stats.total_pages, 5) ||
        !equal(stats.free_pages, 5) ||
        !equal(stats.allocated_pages, 0) ||
        !equal(stats.managed_regions, 2) ||
        !equal(stats.free_regions, 2))
        return 1;

    void *first = phys_page_alloc_below(0x3000U);
    void *second = phys_page_alloc_below(0x3000U);
    void *none = phys_page_alloc_below(0x3000U);

    if ((u64)first != 0x1000U ||
        (u64)second != 0x2000U ||
        none != 0)
        return 2;

    if ((u64)phys_page_alloc() != 0x3000U ||
        (u64)phys_page_alloc() != 0x4000U ||
        (u64)phys_page_alloc() != 0x8000U ||
        phys_page_alloc() != 0)
        return 3;

    if (!phys_memory_get_stats(&stats) ||
        !equal(stats.free_pages, 0) ||
        !equal(stats.allocated_pages, 5))
        return 4;

    phys_page_free(first);
    if (!phys_memory_get_stats(&stats) || !equal(stats.free_pages, 1))
        return 5;

    phys_page_free(first);
    phys_page_free((void *)0x1001U);
    phys_page_free((void *)0xA000U);

    if (!phys_memory_get_stats(&stats) ||
        !equal(stats.free_pages, 1) ||
        !equal(stats.allocated_pages, 4))
        return 6;

    phys_memory_init(&loader);
    if (!phys_memory_get_stats(&stats))
        return 8;
    u64 baseline_free = stats.free_pages;
    u64 baseline_allocated = stats.allocated_pages;
    for (u32 round = 0; round < 100; ++round) {
        void *pages[5];
        for (u32 i = 0; i < 5; ++i) {
            pages[i] = phys_page_alloc();
            if (!pages[i])
                return 9;
        }
        if (!phys_memory_get_stats(&stats) ||
            stats.free_pages != baseline_free - 5 ||
            stats.allocated_pages != baseline_allocated + 5)
            return 10;
        for (u32 i = 5; i > 0; --i)
            phys_page_free(pages[i - 1]);
        if (!phys_memory_get_stats(&stats) ||
            stats.free_pages != baseline_free ||
            stats.allocated_pages != baseline_allocated)
            return 11;
    }

    phys_memory_init(0);
    if (!phys_memory_get_stats(&stats) ||
        !equal(stats.total_pages, 0) ||
        !equal(stats.free_pages, 0) ||
        !equal(stats.managed_regions, 0))
        return 7;

    return 0;
}
