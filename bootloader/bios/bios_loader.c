#include <stdint.h>
#include <stddef.h>

#define E820_BUFFER 0x5000U
#define KERNEL_BUFFER 0x20000U
#define KERNEL_BUFFER_LIMIT 0x60000U
#define KERNEL_MIN_PHYS 0x00400000ULL
#define KERNEL_VIRT_BASE 0xFFFFFFFF80000000ULL
#define PAGE_SIZE 0x1000ULL
#define LARGE_PAGE_SIZE 0x200000ULL
#define PHYSICAL_LIMIT 0x100000000ULL
#define MAX_KERNEL_SPAN 0x04000000ULL
#define MAX_KERNEL_SEGMENTS 32U
#define MAX_MEMMAP_ENTRIES 96U

#define PT_LOAD 1U
#define PF_X 1U
#define TSBP_SIGNATURE 0x50425354U
#define TSLD_SIGNATURE 0x444C5354U
#define MMAP_USABLE 0U
#define MMAP_RESERVED 1U
#define MMAP_ACPI_RECLAIMABLE 2U
#define MMAP_ACPI_NVS 3U
#define MMAP_BAD_MEMORY 6U
#define MMAP_PERSISTENT_MEMORY 7U
#define MMAP_KERNEL 0x1001U

#define PML4_ADDRESS 0x10000U
#define PDPT_ADDRESS 0x11000U
#define PD0_ADDRESS 0x12000U
#define PD1_ADDRESS 0x13000U
#define PD2_ADDRESS 0x14000U
#define PD3_ADDRESS 0x15000U
#define KERNEL_PD_ADDRESS 0x16000U
#define LOADER_DATA_ADDRESS 0x90000U
#define MEMMAP_ADDRESS 0x90100U
#define KERNEL_MAP_ADDRESS 0x90A00U

typedef struct __attribute__((packed)) {
    uint64_t base, length;
    uint32_t type, attributes;
} e820_entry;

typedef struct __attribute__((packed)) {
    uint8_t ident[16];
    uint16_t type, machine;
    uint32_t version;
    uint64_t entry, program_header_offset, section_header_offset;
    uint32_t flags;
    uint16_t header_size, program_header_size, program_header_count;
    uint16_t section_header_size, section_header_count, section_name_index;
} elf64_header;

typedef struct __attribute__((packed)) {
    uint32_t type, flags;
    uint64_t offset, virtual_address, physical_address;
    uint64_t file_size, memory_size, alignment;
} elf64_program_header;

typedef struct {
    uint64_t base, length;
    uint32_t type, flags;
} tsbp_memory_entry;

typedef struct {
    uint64_t base_physical, base_virtual, length;
    uint32_t flags, padding;
} tsbp_kernel_mapping;

typedef struct {
    uint32_t signature, version, flags, padding0;
    uint64_t command_line, memory_map;
    uint32_t memory_map_entries, padding1;
    uint64_t kernel_map;
    uint32_t kernel_map_entries, padding2;
    uint64_t ramdisk, ramdisk_size, acpi_rsdp, smbios_entry, efi_memory_map;
    uint32_t efi_descriptor_size, efi_memory_map_size;
    uint64_t efi_system_table, framebuffer_address, framebuffer_size;
    uint16_t framebuffer_width, framebuffer_height, framebuffer_pitch, framebuffer_bpp;
    uint8_t red_mask_size, red_mask_shift, green_mask_size, green_mask_shift;
    uint8_t blue_mask_size, blue_mask_shift, padding3[2];
} tosaithe_loader_data_64;

typedef struct __attribute__((packed)) {
    uint32_t signature, version, minimum_version, flags;
    uint64_t stack_pointer;
} tosaithe_entry_header_64;

typedef char check_e820[(sizeof(e820_entry) == 24) ? 1 : -1];
typedef char check_ehdr[(sizeof(elf64_header) == 64) ? 1 : -1];
typedef char check_phdr[(sizeof(elf64_program_header) == 56) ? 1 : -1];
typedef char check_mmap[(sizeof(tsbp_memory_entry) == 24) ? 1 : -1];
typedef char check_kmap[(sizeof(tsbp_kernel_mapping) == 32) ? 1 : -1];
typedef char check_loader[(sizeof(tosaithe_loader_data_64) == 144) ? 1 : -1];
typedef char check_entry[(sizeof(tosaithe_entry_header_64) == 24) ? 1 : -1];

extern uint32_t bios_kernel_file_size;
extern uint16_t bios_e820_count;

uint64_t bios_kernel_entry;
uint64_t bios_kernel_stack;

static void debug_string(const char *value)
{
    while (*value) {
        uint8_t byte = (uint8_t)*value++;
        __asm__ volatile("outb %0, %1" : : "a"(byte), "Nd"((uint16_t)0xE9));
    }
}

static void zero_bytes(void *destination, uint32_t length)
{
    uint8_t *out = (uint8_t *)destination;
    while (length--)
        *out++ = 0;
}

static void copy_bytes(void *destination, const void *source, uint32_t length)
{
    uint8_t *out = (uint8_t *)destination;
    const uint8_t *in = (const uint8_t *)source;
    while (length--)
        *out++ = *in++;
}

static uint64_t align_up(uint64_t value, uint64_t alignment)
{
    return (value + alignment - 1U) & ~(alignment - 1U);
}

static uint32_t map_type(const e820_entry *entry)
{
    if (entry->type == 1 && (entry->attributes & 1U))
        return MMAP_USABLE;
    switch (entry->type) {
        case 3: return MMAP_ACPI_RECLAIMABLE;
        case 4: return MMAP_ACPI_NVS;
        case 5: return MMAP_BAD_MEMORY;
        case 7: return MMAP_PERSISTENT_MEMORY;
        default: return MMAP_RESERVED;
    }
}

static int e820_range_usable(uint64_t start, uint64_t length)
{
    const e820_entry *entries = (const e820_entry *)E820_BUFFER;
    uint64_t end = start + length;
    if (!length || end < start || end > PHYSICAL_LIMIT)
        return 0;
    for (uint32_t i = 0; i < bios_e820_count; ++i) {
        uint64_t region_end = entries[i].base + entries[i].length;
        if (map_type(&entries[i]) != MMAP_USABLE || region_end < entries[i].base)
            continue;
        if (entries[i].base <= start && region_end >= end)
            return 1;
    }
    return 0;
}

static int choose_kernel_address(uint64_t span, uint64_t *result)
{
    const e820_entry *entries = (const e820_entry *)E820_BUFFER;
    for (uint32_t i = 0; i < bios_e820_count; ++i) {
        if (map_type(&entries[i]) != MMAP_USABLE)
            continue;
        uint64_t region_end = entries[i].base + entries[i].length;
        if (region_end < entries[i].base || entries[i].base >= PHYSICAL_LIMIT)
            continue;
        if (region_end > PHYSICAL_LIMIT)
            region_end = PHYSICAL_LIMIT;
        uint64_t candidate = entries[i].base;
        if (candidate < KERNEL_MIN_PHYS)
            candidate = KERNEL_MIN_PHYS;
        candidate = align_up(candidate, LARGE_PAGE_SIZE);
        if (candidate <= region_end && span <= region_end - candidate) {
            *result = candidate;
            return 1;
        }
    }
    return 0;
}

static int append_memory_entry(uint32_t *count, uint64_t base,
                               uint64_t length, uint32_t type)
{
    if (!length)
        return 1;
    if (*count >= MAX_MEMMAP_ENTRIES)
        return 0;
    tsbp_memory_entry *entries = (tsbp_memory_entry *)MEMMAP_ADDRESS;
    entries[*count].base = base;
    entries[*count].length = length;
    entries[*count].type = type;
    entries[*count].flags = 0;
    ++*count;
    return 1;
}

static void sort_memory_map(uint32_t count)
{
    tsbp_memory_entry *entries = (tsbp_memory_entry *)MEMMAP_ADDRESS;
    for (uint32_t i = 1; i < count; ++i) {
        tsbp_memory_entry value = entries[i];
        uint32_t j = i;
        while (j && entries[j - 1].base > value.base) {
            entries[j] = entries[j - 1];
            --j;
        }
        entries[j] = value;
    }
}

static int build_memory_map(uint64_t kernel_base, uint64_t kernel_span)
{
    const e820_entry *raw = (const e820_entry *)E820_BUFFER;
    uint64_t kernel_end = kernel_base + kernel_span;
    uint32_t count = 0;
    if (!append_memory_entry(&count, 0, 0x100000ULL, MMAP_RESERVED))
        return 0;

    for (uint32_t i = 0; i < bios_e820_count; ++i) {
        uint64_t start = raw[i].base;
        uint64_t end = start + raw[i].length;
        if (!raw[i].length || end < start || start >= PHYSICAL_LIMIT)
            continue;
        if (end > PHYSICAL_LIMIT)
            end = PHYSICAL_LIMIT;
        if (end <= 0x100000ULL)
            continue;
        if (start < 0x100000ULL)
            start = 0x100000ULL;

        uint32_t type = map_type(&raw[i]);
        if (type == MMAP_USABLE && start < kernel_end && kernel_base < end) {
            if (start < kernel_base &&
                !append_memory_entry(&count, start, kernel_base - start, type))
                return 0;
            if (!append_memory_entry(&count, kernel_base, kernel_span, MMAP_KERNEL))
                return 0;
            if (kernel_end < end &&
                !append_memory_entry(&count, kernel_end, end - kernel_end, type))
                return 0;
        } else if (!append_memory_entry(&count, start, end - start, type)) {
            return 0;
        }
    }

    sort_memory_map(count);
    ((tosaithe_loader_data_64 *)LOADER_DATA_ADDRESS)->memory_map_entries = count;
    return 1;
}

static void build_page_tables(uint64_t kernel_base, uint64_t kernel_span)
{
    uint64_t *pml4 = (uint64_t *)PML4_ADDRESS;
    uint64_t *pdpt = (uint64_t *)PDPT_ADDRESS;
    uint64_t *pd[4] = {
        (uint64_t *)PD0_ADDRESS, (uint64_t *)PD1_ADDRESS,
        (uint64_t *)PD2_ADDRESS, (uint64_t *)PD3_ADDRESS
    };
    uint64_t *kernel_pd = (uint64_t *)KERNEL_PD_ADDRESS;

    zero_bytes((void *)PML4_ADDRESS, 7U * 4096U);
    pml4[0] = PDPT_ADDRESS | 0x003U;
    pml4[256] = PDPT_ADDRESS | 0x003U;
    pml4[511] = PDPT_ADDRESS | 0x003U;

    for (uint32_t directory = 0; directory < 4; ++directory) {
        pdpt[directory] = (uint32_t)(uintptr_t)pd[directory] | 0x003U;
        for (uint32_t page = 0; page < 512; ++page) {
            uint64_t physical = ((uint64_t)directory * 512U + page) * LARGE_PAGE_SIZE;
            uint64_t flags = 0x083U;
            if (!e820_range_usable(physical, LARGE_PAGE_SIZE))
                flags |= 0x018U;
            pd[directory][page] = physical | flags;
        }
    }

    pdpt[510] = KERNEL_PD_ADDRESS | 0x003U;
    uint32_t pages = (uint32_t)(kernel_span / LARGE_PAGE_SIZE);
    for (uint32_t page = 0; page < pages; ++page)
        kernel_pd[page] = (kernel_base + (uint64_t)page * LARGE_PAGE_SIZE) | 0x083U;
}

static int cpu_supports_long_mode(void)
{
    uint32_t eax = 0x80000000U, ebx, ecx, edx;
    __asm__ volatile("cpuid" : "+a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx));
    if (eax < 0x80000001U)
        return 0;
    eax = 0x80000001U;
    __asm__ volatile("cpuid" : "+a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx));
    return (edx & (1U << 29)) != 0;
}

int bios_loader_main(void)
{
    const uint8_t *file = (const uint8_t *)KERNEL_BUFFER;
    uint32_t file_size = bios_kernel_file_size;
    if (!cpu_supports_long_mode()) {
        debug_string("ANGOS_BIOS_FAIL_NO_LONG_MODE\n");
        return 0;
    }
    if (file_size < sizeof(elf64_header) || file_size > KERNEL_BUFFER_LIMIT) {
        debug_string("ANGOS_BIOS_FAIL_KERNEL_SIZE\n");
        return 0;
    }

    const elf64_header *header = (const elf64_header *)file;
    if (header->ident[0] != 0x7F || header->ident[1] != 'E' ||
        header->ident[2] != 'L' || header->ident[3] != 'F' ||
        header->ident[4] != 2 || header->ident[5] != 1 ||
        header->ident[6] != 1 || header->type != 2 ||
        header->machine != 62 || header->version != 1 ||
        header->header_size != sizeof(elf64_header) ||
        header->program_header_size != sizeof(elf64_program_header) ||
        !header->program_header_count || header->program_header_count > 128U ||
        header->program_header_offset > file_size ||
        (uint64_t)header->program_header_count * header->program_header_size >
            (uint64_t)file_size - header->program_header_offset ||
        (header->entry >> 32) != 0xFFFFFFFFU) {
        debug_string("ANGOS_BIOS_FAIL_ELF_HEADER\n");
        return 0;
    }

    const elf64_program_header *programs =
        (const elf64_program_header *)(file + (uint32_t)header->program_header_offset);
    uint64_t lowest = 0, highest = 0;
    uint32_t load_count = 0;
    int entry_executable = 0;

    for (uint32_t i = 0; i < header->program_header_count; ++i) {
        const elf64_program_header *segment = &programs[i];
        if (segment->type != PT_LOAD)
            continue;

        uint64_t end = segment->virtual_address + segment->memory_size;
        if (!segment->memory_size || segment->file_size > segment->memory_size ||
            segment->offset > file_size ||
            segment->file_size > (uint64_t)file_size - segment->offset ||
            end < segment->virtual_address ||
            (segment->virtual_address >> 32) != 0xFFFFFFFFU ||
            segment->virtual_address < KERNEL_VIRT_BASE ||
            (segment->virtual_address & (PAGE_SIZE - 1U)) ||
            segment->alignment != PAGE_SIZE ||
            (segment->offset & (PAGE_SIZE - 1U))) {
            debug_string("ANGOS_BIOS_FAIL_ELF_SEGMENT\n");
            return 0;
        }

        if (!load_count || segment->virtual_address < lowest)
            lowest = segment->virtual_address;
        if (!load_count || end > highest)
            highest = end;
        if ((segment->flags & PF_X) && header->entry >= segment->virtual_address &&
            header->entry < end)
            entry_executable = 1;
        ++load_count;
    }

    if (!load_count || load_count > MAX_KERNEL_SEGMENTS ||
        lowest != KERNEL_VIRT_BASE || !entry_executable || highest <= lowest) {
        debug_string("ANGOS_BIOS_FAIL_ELF_LAYOUT\n");
        return 0;
    }

    uint64_t kernel_span = align_up(highest - lowest, LARGE_PAGE_SIZE);
    if (!kernel_span || kernel_span > MAX_KERNEL_SPAN) {
        debug_string("ANGOS_BIOS_FAIL_KERNEL_SPAN\n");
        return 0;
    }

    uint64_t kernel_base = 0;
    if (!choose_kernel_address(kernel_span, &kernel_base)) {
        debug_string("ANGOS_BIOS_FAIL_KERNEL_MEMORY\n");
        return 0;
    }

    zero_bytes((void *)(uint32_t)kernel_base, (uint32_t)kernel_span);
    tsbp_kernel_mapping *kernel_map = (tsbp_kernel_mapping *)KERNEL_MAP_ADDRESS;
    uint32_t map_count = 0;

    for (uint32_t i = 0; i < header->program_header_count; ++i) {
        const elf64_program_header *segment = &programs[i];
        if (segment->type != PT_LOAD)
            continue;
        uint32_t offset = (uint32_t)(segment->virtual_address - lowest);
        uint32_t destination = (uint32_t)(kernel_base + offset);
        if (segment->file_size)
            copy_bytes((void *)destination, file + (uint32_t)segment->offset,
                       (uint32_t)segment->file_size);
        if (segment->memory_size > segment->file_size)
            zero_bytes((void *)(destination + (uint32_t)segment->file_size),
                       (uint32_t)(segment->memory_size - segment->file_size));

        kernel_map[map_count].base_physical = destination;
        kernel_map[map_count].base_virtual = segment->virtual_address;
        kernel_map[map_count].length = (uint32_t)align_up(segment->memory_size, PAGE_SIZE);
        kernel_map[map_count].flags = segment->flags & 7U;
        kernel_map[map_count].padding = 0;
        ++map_count;
    }

    tosaithe_entry_header_64 *entry_header =
        (tosaithe_entry_header_64 *)(uint32_t)kernel_base;
    if (entry_header->signature != TSBP_SIGNATURE ||
        entry_header->version < 1U || entry_header->minimum_version > 1U ||
        (entry_header->stack_pointer >> 32) != 0xFFFFFFFFU ||
        entry_header->stack_pointer < lowest ||
        entry_header->stack_pointer > highest ||
        !entry_header->stack_pointer) {
        debug_string("ANGOS_BIOS_FAIL_TSBP_HEADER\n");
        return 0;
    }

    tosaithe_loader_data_64 *loader =
        (tosaithe_loader_data_64 *)LOADER_DATA_ADDRESS;
    zero_bytes(loader, sizeof(*loader));
    loader->signature = TSLD_SIGNATURE;
    loader->version = 0;
    loader->memory_map = MEMMAP_ADDRESS;
    loader->kernel_map = KERNEL_MAP_ADDRESS;
    loader->kernel_map_entries = map_count;

    if (!build_memory_map(kernel_base, kernel_span)) {
        debug_string("ANGOS_BIOS_FAIL_MEMORY_MAP\n");
        return 0;
    }

    build_page_tables(kernel_base, kernel_span);
    bios_kernel_entry = header->entry;
    bios_kernel_stack = entry_header->stack_pointer;

    debug_string("ANGOS_BIOS_ELF_LOAD_PASS\n");
    debug_string("ANGOS_BIOS_TSBP_PASS\n");
    debug_string("ANGOS_BIOS_PAGING_READY\n");
    return 1;
}
