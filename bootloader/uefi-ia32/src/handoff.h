#ifndef ANGOS_IA32_HANDOFF_H
#define ANGOS_IA32_HANDOFF_H

#include "../../../kernel/include/tosaithe.h"

#define IA32_HANDOFF_LIMIT 0xBFFFFFFFULL
#define IA32_HANDOFF_BYTES 0x100000U
#define IA32_RAW_MAP_BYTES 0x20000U
#define IA32_MAX_MAP_ENTRIES 2048U
#define IA32_MAX_TABLES 64U
#define IA32_PAGE_PRESENT 1U
#define IA32_PAGE_WRITE 2U
#define IA32_PAGE_LARGE 0x80U

typedef struct {
    uint32_t type;
    uint32_t padding;
    uint64_t physical_start;
    uint64_t virtual_start;
    uint64_t number_of_pages;
    uint64_t attribute;
} IA32_EFI_DESCRIPTOR;

typedef struct {
    tosaithe_loader_data loader;
    tsbp_mmap_entry memory_map[IA32_MAX_MAP_ENTRIES];
    tsbp_kernel_mapping mappings[IA32_MAX_LOAD_SEGMENTS];
    uint8_t raw_map[IA32_RAW_MAP_BYTES];
    uint32_t directory[1024] __attribute__((aligned(4096)));
    uint32_t tables[IA32_MAX_TABLES][1024] __attribute__((aligned(4096)));
    uint32_t table_count;
    uint8_t trampoline[4096] __attribute__((aligned(4096)));
    uint8_t stack[16384] __attribute__((aligned(16)));
} IA32_HANDOFF;

_Static_assert(sizeof(IA32_HANDOFF) <= IA32_HANDOFF_BYTES, "IA-32 handoff exceeds reserved memory");
_Static_assert(sizeof(IA32_EFI_DESCRIPTOR) == 40, "Invalid UEFI descriptor layout");

static uint32_t ia32_memory_type(uint32_t type)
{
    switch (type) {
        case 7: return TSBP_MMAP_USABLE;
        case 8: return TSBP_MMAP_BAD_MEMORY;
        case 9: return TSBP_MMAP_ACPI_RECLAIMABLE;
        case 10: return TSBP_MMAP_ACPI_NVS;
        case 5: return TSBP_MMAP_UEFI_RUNTIME_CODE;
        case 6: return TSBP_MMAP_UEFI_RUNTIME_DATA;
        case 14: return TSBP_MMAP_PERSISTENT_MEMORY;
        default: return TSBP_MMAP_RESERVED;
    }
}

static uint32_t ia32_cache_flags(uint64_t attributes)
{
    if (attributes & 8U) return TSBP_MMAP_CACHE_WB;
    if (attributes & 4U) return TSBP_MMAP_CACHE_WT;
    if (attributes & 1U) return TSBP_MMAP_CACHE_UC;
    if (attributes & 2U) return TSBP_MMAP_CACHE_WC;
    return TSBP_MMAP_CACHE_WB;
}

static int ia32_build_memory_map(
    IA32_HANDOFF *handoff,
    uint32_t raw_size,
    uint32_t descriptor_size
)
{
    if (descriptor_size < sizeof(IA32_EFI_DESCRIPTOR) ||
        !descriptor_size || raw_size % descriptor_size)
        return 0;

    uint32_t count = raw_size / descriptor_size;
    if (count > IA32_MAX_MAP_ENTRIES)
        return 0;

    uint32_t output_count = 0;
    for (uint32_t i = 0; i < count; ++i) {
        const IA32_EFI_DESCRIPTOR *descriptor =
            (const IA32_EFI_DESCRIPTOR *)(handoff->raw_map + i * descriptor_size);
        uint64_t start = descriptor->physical_start;
        if (start >= 0xC0000000ULL)
            continue;
        if ((start & 0xFFFU) || descriptor->number_of_pages > (~0ULL >> 12))
            return 0;
        uint64_t length = descriptor->number_of_pages << 12;
        if (length > 0xC0000000ULL - start)
            length = 0xC0000000ULL - start;
        if (!length)
            continue;

        tsbp_mmap_entry *entry = &handoff->memory_map[output_count++];
        entry->base = (uintptr_t)start;
        entry->length = (uintptr_t)length;
        entry->type = ia32_memory_type(descriptor->type);
        entry->flags = ia32_cache_flags(descriptor->attribute);
        if (descriptor->attribute & 0x8000000000000000ULL)
            entry->flags |= TSBP_MMAP_UEFI_RUNTIME;
    }

    handoff->loader.memmap_entries = output_count;
    handoff->loader.efi_memmap_descr_size = descriptor_size;
    handoff->loader.efi_memmap_size = raw_size;
    return output_count != 0;
}

static int ia32_map_page(IA32_HANDOFF *handoff, uint32_t physical, uint32_t virtual_address)
{
    uint32_t directory_index = virtual_address >> 22;
    uint32_t table_index = (virtual_address >> 12) & 1023U;
    uint32_t entry = handoff->directory[directory_index];
    uint32_t *table;

    if (entry & IA32_PAGE_LARGE) {
        if (handoff->table_count >= IA32_MAX_TABLES)
            return 0;
        table = handoff->tables[handoff->table_count++];
        uint32_t base = entry & 0xFFC00000U;
        for (uint32_t i = 0; i < 1024; ++i)
            table[i] = (base + (i << 12)) | IA32_PAGE_PRESENT | IA32_PAGE_WRITE;
        handoff->directory[directory_index] =
            (uint32_t)(uintptr_t)table | IA32_PAGE_PRESENT | IA32_PAGE_WRITE;
    } else {
        table = (uint32_t *)(uintptr_t)(entry & 0xFFFFF000U);
    }

    table[table_index] = physical | IA32_PAGE_PRESENT | IA32_PAGE_WRITE;
    return 1;
}

static int ia32_build_paging(IA32_HANDOFF *handoff)
{
    for (uint32_t i = 0; i < 1024; ++i)
        handoff->directory[i] = (i << 22) | IA32_PAGE_PRESENT |
            IA32_PAGE_WRITE | IA32_PAGE_LARGE;

    for (uint32_t i = 0; i < handoff->loader.kern_map_entries; ++i) {
        const tsbp_kernel_mapping *mapping = &handoff->mappings[i];
        uint64_t physical = mapping->base_phys & ~0xFFFU;
        uint64_t virtual_address = mapping->base_virt & ~0xFFFU;
        uint64_t end = ((uint64_t)mapping->base_virt + mapping->length + 0xFFFU) & ~0xFFFULL;

        if (physical >= 0xC0000000ULL || virtual_address < 0xC0000000ULL ||
            end > 0x100000000ULL ||
            (uint64_t)mapping->base_phys + mapping->length > 0xC0000000ULL)
            return 0;

        while (virtual_address < end) {
            if (!ia32_map_page(handoff, (uint32_t)physical, (uint32_t)virtual_address))
                return 0;
            physical += 4096U;
            virtual_address += 4096U;
        }
    }
    return 1;
}

extern const uint8_t ia32_trampoline_start[];
extern const uint8_t ia32_trampoline_end[];

__attribute__((naked, noinline, used))
static void ia32_trampoline_template(void)
{
    __asm__ volatile(
        ".globl _ia32_trampoline_start\n"
        "_ia32_trampoline_start:\n"
        "cli\n"
        "cld\n"
        "mov 4(%esp), %ecx\n"
        "mov 8(%esp), %eax\n"
        "mov 12(%esp), %edx\n"
        "mov 16(%esp), %esp\n"
        "mov %cr4, %ebx\n"
        "or $0x10, %ebx\n"
        "mov %ebx, %cr4\n"
        "mov %ecx, %cr3\n"
        "mov %cr0, %ebx\n"
        "or $0x80000000, %ebx\n"
        "mov %ebx, %cr0\n"
        "mov %eax, %edi\n"
        "mov %edx, %esi\n"
        "mov $0x3F8, %dx\n"
        "mov $0x54, %al\n"
        "outb %al, %dx\n"
        "mov %edi, %eax\n"
        "mov %esi, %edx\n"
        "jmp *%edx\n"
        ".globl _ia32_trampoline_end\n"
        "_ia32_trampoline_end:\n"
    );
}

static int ia32_prepare_handoff(
    EFI_BOOT_SERVICES *bs,
    const ELF32_HEADER *header,
    const void *file_data,
    IA32_HANDOFF **result
)
{
    uint32_t cr0, cr4;
    __asm__ volatile("mov %%cr0, %0" : "=r"(cr0));
    __asm__ volatile("mov %%cr4, %0" : "=r"(cr4));
    uint32_t eax = 1, ebx, ecx, edx;
    __asm__ volatile("cpuid" : "+a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx));
    if ((cr0 & 0x80000000U) || (cr4 & 0x20U) || !(edx & 8U))
        return 0;

    uint64_t address = IA32_HANDOFF_LIMIT;
    EFI_UINTN pages = IA32_HANDOFF_BYTES / EFI_PAGE_SIZE;
    EFI_STATUS status = bs->allocate_pages(1U, EFI_LOADER_DATA, pages, &address);
    if (EFI_ERROR(status) || address > IA32_HANDOFF_LIMIT ||
        address + IA32_HANDOFF_BYTES > 0xC0000000ULL)
        return 0;

    IA32_HANDOFF *handoff = (IA32_HANDOFF *)(uintptr_t)address;
    zero_memory(handoff, sizeof(*handoff));
    handoff->loader.signature = TOSAITHE_LOADER_SIGNATURE;
    handoff->loader.version = 1;
    handoff->loader.memmap = handoff->memory_map;
    handoff->loader.kern_map = handoff->mappings;
    handoff->loader.efi_memmap = handoff->raw_map;

    const ELF32_PROGRAM_HEADER *segments =
        (const ELF32_PROGRAM_HEADER *)((const uint8_t *)file_data + header->program_header_offset);
    for (uint32_t i = 0; i < header->program_header_count; ++i) {
        const ELF32_PROGRAM_HEADER *segment = &segments[i];
        if (segment->type != 1)
            continue;
        if (!segment->memory_size || segment->physical_address >= 0xC0000000U ||
            segment->virtual_address < 0xC0000000U ||
            (uint64_t)segment->physical_address + segment->memory_size > 0xC0000000ULL)
            goto fail;

        tsbp_kernel_mapping *mapping =
            &handoff->mappings[handoff->loader.kern_map_entries++];
        mapping->base_phys = segment->physical_address;
        mapping->base_virt = segment->virtual_address;
        mapping->length = segment->memory_size;
        mapping->flags = segment->flags;
    }

    uint32_t trampoline_size =
        (uint32_t)(ia32_trampoline_end - ia32_trampoline_start);
    if (!trampoline_size || trampoline_size > sizeof(handoff->trampoline))
        goto fail;
    memcpy(handoff->trampoline, ia32_trampoline_start, trampoline_size);
    *result = handoff;
    return 1;

fail:
    bs->free_pages(address, pages);
    return 0;
}

static EFI_STATUS ia32_exit_boot_services(
    EFI_HANDLE image_handle,
    EFI_BOOT_SERVICES *bs,
    IA32_HANDOFF *handoff
)
{
    for (uint32_t attempt = 0; attempt < 8; ++attempt) {
        EFI_UINTN size = sizeof(handoff->raw_map);
        EFI_UINTN key = 0;
        EFI_UINTN descriptor_size = 0;
        uint32_t version = 0;
        serial_write("IA32: image handle ");
        serial_hex32((uint32_t)(uintptr_t)image_handle);
        serial_write("IA32: ExitBootServices address ");
        serial_hex32((uint32_t)(uintptr_t)bs->exit_boot_services);
        serial_write("IA32: fetching final memory map\r\n");
        EFI_STATUS status = bs->get_memory_map(
            &size, handoff->raw_map, &key, &descriptor_size, &version
        );
        if (EFI_ERROR(status)) {
            serial_write("IA32: GetMemoryMap failed\r\n");
            return status;
        }
        __asm__ volatile("outb %0, %1" :: "a"((uint8_t)'G'), "Nd"((uint16_t)0xE9));
        if (version != 1 || !ia32_build_memory_map(handoff, size, descriptor_size)) {
            serial_write("IA32: memory map conversion failed\r\n");
            return 1;
        }
        __asm__ volatile("outb %0, %1" :: "a"((uint8_t)'C'), "Nd"((uint16_t)0xE9));
        __asm__ volatile("outb %0, %1" :: "a"((uint8_t)'E'), "Nd"((uint16_t)0xE9));
        __asm__ volatile("cld" ::: "cc", "memory");
        status = bs->exit_boot_services(image_handle, key);
        __asm__ volatile("outb %0, %1" :: "a"((uint8_t)'R'), "Nd"((uint16_t)0xE9));
        if (status == EFI_SUCCESS)
            return EFI_SUCCESS;
        if (status != 0x80000002U) {
            serial_write("IA32: ExitBootServices returned ");
            serial_hex32(status);
            return status;
        }
        serial_write("IA32: memory map key changed; retrying\r\n");
    }
    return 0x80000002U;
}

typedef void (EFIAPI *IA32_TRAMPOLINE)(uint32_t, tosaithe_loader_data *, uint32_t, uint32_t);

__attribute__((noreturn))
static void ia32_enter_kernel(IA32_HANDOFF *handoff, uint32_t entry)
{
    IA32_TRAMPOLINE trampoline = (IA32_TRAMPOLINE)(uintptr_t)handoff->trampoline;
    uint32_t stack = (uint32_t)(uintptr_t)(handoff->stack + sizeof(handoff->stack));
    trampoline((uint32_t)(uintptr_t)handoff->directory, &handoff->loader, entry, stack);
    __builtin_unreachable();
}

#endif
