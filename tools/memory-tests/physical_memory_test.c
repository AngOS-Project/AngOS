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

    tsbp_mmap_entry handoff[] = {
        {0x1000U, 0x9000U, TSBP_MMAP_USABLE, 0},
        {0x3001U, 0x1FFEU, TSBP_MMAP_RESERVED, 0},
        {0x7000U, 0x1000U, TSBP_MMAP_RESERVED, 0}
    };
    loader.memmap = handoff;
    loader.memmap_entries = sizeof(handoff) / sizeof(handoff[0]);
    phys_memory_init(&loader);

    if (!phys_memory_get_stats(&stats) || stats.total_pages != 6 ||
        stats.free_regions != 3)
        return 8;

    const u64 expected[] = {0x1000U, 0x2000U, 0x5000U, 0x6000U, 0x8000U, 0x9000U};
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); ++i) {
        if ((u64)phys_page_alloc() != expected[i])
            return 9;
    }
    if (phys_page_alloc() != 0)
        return 10;

    phys_memory_init(0);
    if (!phys_memory_get_stats(&stats) ||
        !equal(stats.total_pages, 0) ||
        !equal(stats.free_pages, 0) ||
        !equal(stats.managed_regions, 0))
        return 7;

    return 0;
}
