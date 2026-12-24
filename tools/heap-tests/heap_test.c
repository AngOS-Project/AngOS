#include <assert.h>
#include <memory.h>
#include <tosaithe.h>
#include <stdlib.h>

#define TEST_MAPPING_COUNT 16U
#define TEST_ALLOCATION_COUNT 0x200U

void *malloc_heap(size_t size, int heap);

typedef struct {
    u64 virtual_page;
    u64 physical_page;
    bool used;
} test_mapping;

static test_mapping mappings[TEST_MAPPING_COUNT];

void diagnostics_log(const char *message) {
    (void)message;
}

bool init_paging(const tosaithe_loader_data *loader_data) {
    return loader_data != 0;
}

bool map_page(void *physical, void *virtual_address) {
    for (u32 i = 0; i < TEST_MAPPING_COUNT; ++i) {
        if (mappings[i].used &&
            mappings[i].virtual_page == ((u64)virtual_address & ~(u64)(PAGE_SIZE - 1)))
            return false;
    }
    for (u32 i = 0; i < TEST_MAPPING_COUNT; ++i) {
        if (!mappings[i].used) {
            mappings[i].used = true;
            mappings[i].virtual_page =
                (u64)virtual_address & ~(u64)(PAGE_SIZE - 1);
            mappings[i].physical_page =
                (u64)physical & ~(u64)(PAGE_SIZE - 1);
            return true;
        }
    }
    return false;
}

bool map_user_page(void *physical, void *virtual_address) {
    return map_page(physical, virtual_address);
}

void *find_physaddr(void *virtual_address) {
    u64 address = (u64)virtual_address;
    u64 page = address & ~(u64)(PAGE_SIZE - 1);
    for (u32 i = 0; i < TEST_MAPPING_COUNT; ++i) {
        if (mappings[i].used && mappings[i].virtual_page == page)
            return (void *)(mappings[i].physical_page +
                            (address & (PAGE_SIZE - 1)));
    }
    return 0;
}

bool unmap_page(void *virtual_address) {
    u64 page = (u64)virtual_address & ~(u64)(PAGE_SIZE - 1);
    for (u32 i = 0; i < TEST_MAPPING_COUNT; ++i) {
        if (mappings[i].used && mappings[i].virtual_page == page) {
            mappings[i].used = false;
            return true;
        }
    }
    return false;
}

static u32 mapping_count(void) {
    u32 count = 0;
    for (u32 i = 0; i < TEST_MAPPING_COUNT; ++i)
        if (mappings[i].used)
            ++count;
    return count;
}

int main(void) {
    tsbp_mmap_entry entries[] = {
        {0x1000U, 0x100000U, TSBP_MMAP_USABLE, 0}
    };
    tosaithe_loader_data loader = {0};
    loader.memmap = entries;
    loader.memmap_entries = 1;

    phys_memory_init(&loader);
    assert(init_memory(&loader));
    assert(mapping_count() == 0);

    assert(malloc(0) == 0);
    assert(malloc_heap(16, -1) == 0);
    assert(malloc_heap(16, 2) == 0);

    void *first = malloc(1);
    void *second = malloc(16);
    assert(first == (void *)0x1800000000ULL);
    assert(second == (void *)0x1800000010ULL);
    assert(((u64)first & 15U) == 0);
    assert(mapping_count() == 1);

    free(first);
    assert(mapping_count() == 1);
    free(second);
    assert(mapping_count() == 0);

    void *allocations[TEST_ALLOCATION_COUNT];
    for (u32 i = 0; i < TEST_ALLOCATION_COUNT; ++i) {
        allocations[i] = malloc(16);
        assert(allocations[i] != 0);
    }
    assert(malloc(16) == 0);
    for (u32 i = 0; i < TEST_ALLOCATION_COUNT; ++i)
        free(allocations[i]);
    assert(mapping_count() == 0);

    physical_memory_stats stats;
    assert(phys_memory_get_stats(&stats));
    assert(stats.free_pages == stats.total_pages);
    assert(stats.allocated_pages == 0);

    free((void *)0x1800000000ULL);
    free((void *)0x2000000000ULL);
    return 0;
}
