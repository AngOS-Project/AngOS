#include <stdint.h>
#include "elf32.h"

typedef uint32_t EFI_STATUS;
typedef uint32_t EFI_UINTN;
typedef void *EFI_HANDLE;
typedef uint16_t CHAR16;

#define EFIAPI __attribute__((cdecl))
#define EFI_SUCCESS 0U
#define EFI_INVALID_PARAMETER 0x80000002U
#define EFI_ERROR_BIT 0x80000000U
#define EFI_ERROR(status) (((status) & EFI_ERROR_BIT) != 0)
#define EFI_LOADER_DATA 2U
#define EFI_FILE_MODE_READ 1ULL
#define EFI_ALLOCATE_MAX_ADDRESS 1U
#define EFI_ALLOCATE_ADDRESS 2U
#define EFI_PAGE_SIZE 4096U
#define EFI_MEMORY_BUFFER_PAGES 256U
#define IA32_MAX_LOAD_SEGMENTS 128U
#define IA32_MAX_MEMORY_MAP_ENTRIES 2048U
#define IA32_KERNEL_VIRTUAL_BASE 0xC0000000U
#define IA32_IDENTITY_LIMIT 0xC0000000U
#define IA32_MAX_PHYSICAL_ADDRESS 0xBFFFFFFFULL
#define IA32_PAGE_PRESENT 0x001U
#define IA32_PAGE_WRITE 0x002U
#define IA32_PAGE_LARGE 0x080U

void *memcpy(void *destination, const void *source, uint32_t size)
{
    volatile uint8_t *out = (volatile uint8_t *)destination;
    const volatile uint8_t *in = (const volatile uint8_t *)source;
    for (uint32_t i = 0; i < size; ++i)
        out[i] = in[i];
    return destination;
}

static void zero_memory(void *destination, uint32_t size)
{
    volatile uint8_t *out = (volatile uint8_t *)destination;
    for (uint32_t i = 0; i < size; ++i)
        out[i] = 0;
}

typedef struct {
    uint64_t signature;
    uint32_t revision;
    uint32_t header_size;
    uint32_t crc32;
    uint32_t reserved;
} EFI_TABLE_HEADER;

typedef struct {
    uint32_t data1;
    uint16_t data2;
    uint16_t data3;
    uint8_t data4[8];
} EFI_GUID;

typedef struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL;
typedef EFI_STATUS (EFIAPI *EFI_TEXT_RESET)(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *, uint8_t);
typedef EFI_STATUS (EFIAPI *EFI_TEXT_STRING)(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *, const CHAR16 *);

struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL {
    EFI_TEXT_RESET reset;
    EFI_TEXT_STRING output_string;
};

#pragma pack(push, 4)
typedef struct {
    uint32_t type;
    uint32_t pad;
    uint64_t physical_start;
    uint64_t virtual_start;
    uint64_t number_of_pages;
    uint64_t attribute;
} EFI_MEMORY_DESCRIPTOR;

typedef struct {
    uint32_t signature;
    uint32_t version;
    uint32_t min_reqd_version;
    uint32_t flags;
    uint32_t stack_ptr;
} TOSAITHE_ENTRY_HEADER;

typedef struct {
    uint32_t base;
    uint32_t length;
    uint32_t type;
    uint32_t flags;
} TSBP_MMAP_ENTRY;

typedef struct {
    uint32_t base_phys;
    uint32_t base_virt;
    uint32_t length;
    uint32_t flags;
} TSBP_KERNEL_MAPPING;

typedef struct {
    uint32_t signature;
    uint32_t version;
    uint32_t flags;
    const char *cmdline;
    TSBP_MMAP_ENTRY *memmap;
    uint32_t memmap_entries;
    TSBP_KERNEL_MAPPING *kern_map;
    uint32_t kern_map_entries;
    void *ramdisk;
    uint64_t ramdisk_size;
    void *acpi_rdsp;
    void *smbios3_entry;
    void *efi_memmap;
    uint32_t efi_memmap_descr_size;
    uint32_t efi_memmap_size;
    void *efi_system_table;
    void *framebuffer_addr;
    uint32_t framebuffer_size;
    uint16_t framebuffer_width;
    uint16_t framebuffer_height;
    uint16_t framebuffer_pitch;
    uint16_t framebuffer_bpp;
    uint8_t red_mask_size;
    uint8_t red_mask_shift;
    uint8_t green_mask_size;
    uint8_t green_mask_shift;
    uint8_t blue_mask_size;
    uint8_t blue_mask_shift;
} TOSAITHE_LOADER_DATA;
#pragma pack(pop)

#define TOSAITHE_SIGNATURE 0x50425354U
#define TOSAITHE_LOADER_SIGNATURE 0x444C5354U
#define TSBP_MMAP_USABLE 0U
#define TSBP_MMAP_RESERVED 1U
#define TSBP_MMAP_ACPI_RECLAIMABLE 2U
#define TSBP_MMAP_ACPI_NVS 3U
#define TSBP_MMAP_UEFI_RUNTIME_CODE 4U
#define TSBP_MMAP_UEFI_RUNTIME_DATA 5U
#define TSBP_MMAP_BAD_MEMORY 6U
#define TSBP_MMAP_PERSISTENT_MEMORY 7U
#define TSBP_MMAP_KERNEL 0x1001U
#define TSBP_MMAP_CACHE_WB 0U
#define TSBP_MMAP_CACHE_WT 1U
#define TSBP_MMAP_CACHE_UC 2U
#define TSBP_MMAP_CACHE_WP 4U
#define TSBP_MMAP_CACHE_WC 5U
#define TSBP_MMAP_UEFI_RUNTIME 0x10U

_Static_assert(sizeof(EFI_MEMORY_DESCRIPTOR) == 40, "Invalid IA-32 EFI memory descriptor layout");
_Static_assert(sizeof(TOSAITHE_ENTRY_HEADER) == 20, "Invalid Tosaithe entry header layout");
_Static_assert(sizeof(TSBP_MMAP_ENTRY) == 16, "Invalid Tosaithe memory map entry layout");
_Static_assert(sizeof(TSBP_KERNEL_MAPPING) == 16, "Invalid Tosaithe kernel mapping layout");
_Static_assert(sizeof(TOSAITHE_LOADER_DATA) == 92, "Invalid IA-32 Tosaithe loader data layout");

typedef EFI_STATUS (EFIAPI *EFI_ALLOCATE_PAGES)(uint32_t, uint32_t, EFI_UINTN, uint64_t *);
typedef EFI_STATUS (EFIAPI *EFI_FREE_PAGES)(uint64_t, EFI_UINTN);
typedef EFI_STATUS (EFIAPI *EFI_GET_MEMORY_MAP)(EFI_UINTN *, EFI_MEMORY_DESCRIPTOR *, EFI_UINTN *, EFI_UINTN *, uint32_t *);
typedef EFI_STATUS (EFIAPI *EFI_ALLOCATE_POOL)(uint32_t, EFI_UINTN, void **);
typedef EFI_STATUS (EFIAPI *EFI_FREE_POOL)(void *);
typedef EFI_STATUS (EFIAPI *EFI_HANDLE_PROTOCOL)(EFI_HANDLE, const EFI_GUID *, void **);
typedef EFI_STATUS (EFIAPI *EFI_EXIT_BOOT_SERVICES)(EFI_HANDLE, EFI_UINTN);

typedef struct {
    EFI_TABLE_HEADER header;
    void *raise_tpl;
    void *restore_tpl;
    EFI_ALLOCATE_PAGES allocate_pages;
    EFI_FREE_PAGES free_pages;
    EFI_GET_MEMORY_MAP get_memory_map;
    EFI_ALLOCATE_POOL allocate_pool;
    EFI_FREE_POOL free_pool;
    void *create_event;
    void *set_timer;
    void *wait_for_event;
    void *signal_event;
    void *close_event;
    void *check_event;
    void *install_protocol_interface;
    void *reinstall_protocol_interface;
    void *uninstall_protocol_interface;
    EFI_HANDLE_PROTOCOL handle_protocol;
    void *reserved;
    void *register_protocol_notify;
    void *locate_handle;
    void *locate_device_path;
    void *install_configuration_table;
    void *load_image;
    void *start_image;
    void *exit;
    void *unload_image;
    EFI_EXIT_BOOT_SERVICES exit_boot_services;
} EFI_BOOT_SERVICES;

_Static_assert(__builtin_offsetof(EFI_BOOT_SERVICES, exit_boot_services) == 128, "Invalid IA-32 EFI boot services layout");

typedef struct {
    EFI_TABLE_HEADER header;
    CHAR16 *firmware_vendor;
    uint32_t firmware_revision;
    EFI_HANDLE console_in_handle;
    void *console_in;
    EFI_HANDLE console_out_handle;
    EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *console_out;
    EFI_HANDLE standard_error_handle;
    void *standard_error;
    void *runtime_services;
    EFI_BOOT_SERVICES *boot_services;
    EFI_UINTN number_of_table_entries;
    void *configuration_table;
} EFI_SYSTEM_TABLE;

typedef struct {
    uint32_t revision;
    EFI_HANDLE parent_handle;
    EFI_SYSTEM_TABLE *system_table;
    EFI_HANDLE device_handle;
    void *file_path;
    void *reserved;
    uint32_t load_options_size;
    void *load_options;
    void *image_base;
} EFI_LOADED_IMAGE_PROTOCOL;

typedef struct EFI_FILE_PROTOCOL EFI_FILE_PROTOCOL;
typedef struct EFI_SIMPLE_FILE_SYSTEM_PROTOCOL EFI_SIMPLE_FILE_SYSTEM_PROTOCOL;

typedef EFI_STATUS (EFIAPI *EFI_FILE_OPEN)(EFI_FILE_PROTOCOL *, EFI_FILE_PROTOCOL **, const CHAR16 *, uint64_t, uint64_t);
typedef EFI_STATUS (EFIAPI *EFI_FILE_CLOSE)(EFI_FILE_PROTOCOL *);
typedef EFI_STATUS (EFIAPI *EFI_FILE_READ)(EFI_FILE_PROTOCOL *, EFI_UINTN *, void *);
typedef EFI_STATUS (EFIAPI *EFI_FILE_GET_INFO)(EFI_FILE_PROTOCOL *, const EFI_GUID *, EFI_UINTN *, void *);
typedef EFI_STATUS (EFIAPI *EFI_OPEN_VOLUME)(EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *, EFI_FILE_PROTOCOL **);

struct EFI_FILE_PROTOCOL {
    uint64_t revision;
    EFI_FILE_OPEN open;
    EFI_FILE_CLOSE close;
    void *delete_file;
    EFI_FILE_READ read;
    void *write;
    void *get_position;
    void *set_position;
    EFI_FILE_GET_INFO get_info;
    void *set_info;
    void *flush;
};

struct EFI_SIMPLE_FILE_SYSTEM_PROTOCOL {
    uint64_t revision;
    EFI_OPEN_VOLUME open_volume;
};

static const EFI_GUID loaded_image_guid = {
    0x5B1B31A1U, 0x9562, 0x11D2,
    {0x8E, 0x3F, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B}
};

static const EFI_GUID simple_fs_guid = {
    0x964E5B22U, 0x6459, 0x11D2,
    {0x8E, 0x39, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B}
};

static const EFI_GUID file_info_guid = {
    0x09576E92U, 0x6D3F, 0x11D2,
    {0x8E, 0x39, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B}
};

static TOSAITHE_LOADER_DATA loader_data;
static TSBP_MMAP_ENTRY memory_map[IA32_MAX_MEMORY_MAP_ENTRIES];
static TSBP_KERNEL_MAPPING kernel_map[IA32_MAX_LOAD_SEGMENTS];
static uint32_t *page_directory;
static uint32_t *kernel_page_tables[256];

static void write_text(EFI_SYSTEM_TABLE *system_table, const CHAR16 *message)
{
    if (system_table && system_table->console_out &&
        system_table->console_out->output_string)
        system_table->console_out->output_string(system_table->console_out, message);
}

static EFI_STATUS allocate_pages_below(
    EFI_BOOT_SERVICES *bs,
    EFI_UINTN pages,
    uint64_t *address
)
{
    uint64_t maximum = IA32_MAX_PHYSICAL_ADDRESS;
    EFI_STATUS status = bs->allocate_pages(
        EFI_ALLOCATE_MAX_ADDRESS, EFI_LOADER_DATA, pages, &maximum
    );
    if (!EFI_ERROR(status))
        *address = maximum;
    return status;
}

static uint32_t memory_flags(uint64_t attributes)
{
    uint32_t flags = TSBP_MMAP_CACHE_UC;
    if (attributes & 0x8ULL)
        flags = TSBP_MMAP_CACHE_WB;
    else if (attributes & 0x4ULL)
        flags = TSBP_MMAP_CACHE_WT;
    else if (attributes & 0x2ULL)
        flags = TSBP_MMAP_CACHE_WC;
    else if (attributes & 0x1000ULL)
        flags = TSBP_MMAP_CACHE_WP;
    if (attributes & 0x8000000000000000ULL)
        flags |= TSBP_MMAP_UEFI_RUNTIME;
    return flags;
}

static uint32_t memory_type(uint32_t type)
{
    switch (type) {
    case 5:
        return TSBP_MMAP_UEFI_RUNTIME_CODE;
    case 6:
        return TSBP_MMAP_UEFI_RUNTIME_DATA;
    case 7:
        return TSBP_MMAP_USABLE;
    case 8:
        return TSBP_MMAP_BAD_MEMORY;
    case 9:
        return TSBP_MMAP_ACPI_RECLAIMABLE;
    case 10:
        return TSBP_MMAP_ACPI_NVS;
    case 14:
        return TSBP_MMAP_PERSISTENT_MEMORY;
    default:
        return TSBP_MMAP_RESERVED;
    }
}

static int build_tosaithe_memory_map(
    EFI_MEMORY_DESCRIPTOR *efi_map,
    EFI_UINTN map_size,
    EFI_UINTN descriptor_size
)
{
    if (!efi_map || descriptor_size < sizeof(EFI_MEMORY_DESCRIPTOR) ||
        !descriptor_size || map_size % descriptor_size)
        return 0;

    uint32_t count = 0;
    uint32_t descriptor_count = map_size / descriptor_size;
    for (uint32_t i = 0; i < descriptor_count; ++i) {
        EFI_MEMORY_DESCRIPTOR *descriptor =
            (EFI_MEMORY_DESCRIPTOR *)((uint8_t *)efi_map + i * descriptor_size);
        if (descriptor->physical_start >= 0x100000000ULL ||
            !descriptor->number_of_pages)
            continue;

        uint64_t end = descriptor->physical_start +
            descriptor->number_of_pages * EFI_PAGE_SIZE;
        if (end < descriptor->physical_start)
            continue;
        if (end > 0x100000000ULL)
            end = 0x100000000ULL;

        uint64_t length = end - descriptor->physical_start;
        if (!length || length > 0xFFFFFFFFULL ||
            count >= IA32_MAX_MEMORY_MAP_ENTRIES)
            return 0;

        memory_map[count].base = (uint32_t)descriptor->physical_start;
        memory_map[count].length = (uint32_t)length;
        memory_map[count].type = memory_type(descriptor->type);
        memory_map[count].flags = memory_flags(descriptor->attribute);
        ++count;
    }

    return (int)count;
}

static int allocate_kernel_segments(
    EFI_BOOT_SERVICES *bs,
    const void *file_data,
    const ELF32_HEADER *header,
    uint64_t *allocation_base,
    EFI_UINTN *allocation_pages
)
{
    const ELF32_PROGRAM_HEADER *segments =
        (const ELF32_PROGRAM_HEADER *)((const uint8_t *)file_data +
            header->program_header_offset);
    uint32_t lowest = 0xFFFFFFFFU;
    uint32_t highest = 0;
    uint32_t loadable = 0;

    for (uint32_t i = 0; i < header->program_header_count; ++i) {
        const ELF32_PROGRAM_HEADER *segment = &segments[i];
        if (segment->type != 1)
            continue;
        uint32_t start = segment->physical_address & ~(EFI_PAGE_SIZE - 1U);
        uint64_t end = (uint64_t)segment->physical_address + segment->memory_size;
        if (start < lowest)
            lowest = start;
        if (end > highest)
            highest = (uint32_t)end;
        ++loadable;
    }

    if (!loadable || highest <= lowest || highest >= IA32_IDENTITY_LIMIT)
        return 0;

    uint32_t span = highest - lowest;
    EFI_UINTN pages = (span + EFI_PAGE_SIZE - 1U) / EFI_PAGE_SIZE;
    uint64_t address = lowest;
    EFI_STATUS status = bs->allocate_pages(
        EFI_ALLOCATE_ADDRESS, EFI_LOADER_DATA, pages, &address
    );
    if (EFI_ERROR(status) || address != lowest)
        return 0;

    zero_memory((void *)(uintptr_t)address, pages * EFI_PAGE_SIZE);

    for (uint32_t i = 0; i < header->program_header_count; ++i) {
        const ELF32_PROGRAM_HEADER *segment = &segments[i];
        if (segment->type != 1)
            continue;
        uint8_t *destination = (uint8_t *)(uintptr_t)segment->physical_address;
        memcpy(destination, (const uint8_t *)file_data + segment->offset,
            segment->file_size);
        zero_memory(destination + segment->file_size,
            segment->memory_size - segment->file_size);
    }

    *allocation_base = address;
    *allocation_pages = pages;
    return 1;
}

static void *allocate_page_below(EFI_BOOT_SERVICES *bs)
{
    uint64_t address = 0;
    if (EFI_ERROR(allocate_pages_below(bs, 1, &address)))
        return 0;
    zero_memory((void *)(uintptr_t)address, EFI_PAGE_SIZE);
    return (void *)(uintptr_t)address;
}

static uint32_t *get_kernel_page_table(
    EFI_BOOT_SERVICES *bs,
    uint32_t directory_index
)
{
    if (directory_index < 768U || directory_index >= 1024U)
        return 0;
    uint32_t slot = directory_index - 768U;
    if (kernel_page_tables[slot])
        return kernel_page_tables[slot];

    uint32_t *table = (uint32_t *)allocate_page_below(bs);
    if (!table)
        return 0;

    kernel_page_tables[slot] = table;
    page_directory[directory_index] =
        (uint32_t)(uintptr_t)table | IA32_PAGE_PRESENT | IA32_PAGE_WRITE;
    return table;
}

static int build_initial_page_tables(
    EFI_BOOT_SERVICES *bs,
    const void *file_data,
    const ELF32_HEADER *header
)
{
    page_directory = (uint32_t *)allocate_page_below(bs);
    if (!page_directory)
        return 0;

    for (uint32_t i = 0; i < 768U; ++i)
        page_directory[i] = (i << 22) |
            IA32_PAGE_PRESENT | IA32_PAGE_WRITE | IA32_PAGE_LARGE;

    const ELF32_PROGRAM_HEADER *segments =
        (const ELF32_PROGRAM_HEADER *)((const uint8_t *)file_data +
            header->program_header_offset);

    uint32_t mapping_count = 0;
    for (uint32_t i = 0; i < header->program_header_count; ++i) {
        const ELF32_PROGRAM_HEADER *segment = &segments[i];
        if (segment->type != 1)
            continue;
        if (mapping_count >= IA32_MAX_LOAD_SEGMENTS)
            return 0;

        kernel_map[mapping_count++] = (TSBP_KERNEL_MAPPING) {
            segment->physical_address,
            segment->virtual_address,
            segment->memory_size,
            segment->flags & 7U
        };

        uint32_t virtual_start = segment->virtual_address & ~(EFI_PAGE_SIZE - 1U);
        uint32_t physical_start = segment->physical_address & ~(EFI_PAGE_SIZE - 1U);
        uint64_t virtual_end = (uint64_t)segment->virtual_address +
            segment->memory_size;
        uint32_t virtual_limit = (uint32_t)((virtual_end + EFI_PAGE_SIZE - 1U) &
            ~(uint64_t)(EFI_PAGE_SIZE - 1U));

        for (uint32_t virtual_address = virtual_start;
             virtual_address < virtual_limit;
             virtual_address += EFI_PAGE_SIZE) {
            uint32_t directory_index = virtual_address >> 22;
            uint32_t table_index = (virtual_address >> 12) & 0x3FFU;
            uint32_t *table = get_kernel_page_table(bs, directory_index);
            if (!table)
                return 0;

            uint32_t physical_address = physical_start +
                (virtual_address - virtual_start);
            uint32_t flags = IA32_PAGE_PRESENT;
            if (segment->flags & 2U)
                flags |= IA32_PAGE_WRITE;

            if (table[table_index] & IA32_PAGE_PRESENT) {
                if ((table[table_index] & 0xFFFFF000U) != physical_address)
                    return 0;
            } else {
                table[table_index] = physical_address | flags;
            }
        }
    }

    loader_data.kern_map = kernel_map;
    loader_data.kern_map_entries = mapping_count;
    return mapping_count != 0;
}

static void build_loader_data(
    EFI_SYSTEM_TABLE *system_table,
    EFI_MEMORY_DESCRIPTOR *efi_map,
    EFI_UINTN map_size,
    EFI_UINTN descriptor_size
)
{
    int count = build_tosaithe_memory_map(efi_map, map_size, descriptor_size);
    loader_data.signature = TOSAITHE_LOADER_SIGNATURE;
    loader_data.version = 1;
    loader_data.flags = 0;
    loader_data.cmdline = 0;
    loader_data.memmap = memory_map;
    loader_data.memmap_entries = count > 0 ? (uint32_t)count : 0;
    loader_data.efi_memmap = efi_map;
    loader_data.efi_memmap_descr_size = descriptor_size;
    loader_data.efi_memmap_size = map_size;
    loader_data.efi_system_table = system_table;
}

static __attribute__((noreturn)) void enter_kernel(
    uint32_t directory,
    uint32_t entry,
    uint32_t handoff
)
{
    register uint32_t directory_register __asm__("ecx") = directory;
    register uint32_t entry_register __asm__("edx") = entry;
    register uint32_t handoff_register __asm__("eax") = handoff;

    __asm__ volatile(
        "cli\n"
        "movl %%ecx, %%cr3\n"
        "movl %%cr4, %%ecx\n"
        "orl $0x10, %%ecx\n"
        "movl %%ecx, %%cr4\n"
        "movl %%cr0, %%ecx\n"
        "orl $0x80000000, %%ecx\n"
        "movl %%ecx, %%cr0\n"
        "jmp *%%edx\n"
        :
        : "c"(directory_register), "d"(entry_register), "a"(handoff_register)
        : "memory"
    );

    __builtin_unreachable();
}

EFI_STATUS EFIAPI EfiMain(EFI_HANDLE image_handle, EFI_SYSTEM_TABLE *system_table)
{
    if (!system_table || !system_table->boot_services)
        return 1;

    EFI_BOOT_SERVICES *bs = system_table->boot_services;
    if (!bs->handle_protocol || !bs->allocate_pages || !bs->free_pages ||
        !bs->get_memory_map || !bs->exit_boot_services)
        return 1;

    EFI_LOADED_IMAGE_PROTOCOL *loaded_image = 0;
    EFI_STATUS status = bs->handle_protocol(
        image_handle, &loaded_image_guid, (void **)&loaded_image
    );
    if (EFI_ERROR(status) || !loaded_image || !loaded_image->device_handle || !loaded_image->image_base)
        return status ? status : 1;

    uint32_t image_start = (uint32_t)(uintptr_t)loaded_image->image_base;
    uint32_t stack_pointer;
    __asm__ volatile("movl %%esp, %0" : "=r"(stack_pointer));
    if (image_start >= IA32_IDENTITY_LIMIT ||
        stack_pointer >= IA32_IDENTITY_LIMIT ||
        (uint32_t)(uintptr_t)system_table >= IA32_IDENTITY_LIMIT ||
        (uint32_t)(uintptr_t)bs >= IA32_IDENTITY_LIMIT)
        return 1;

    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *fs = 0;
    status = bs->handle_protocol(
        loaded_image->device_handle, &simple_fs_guid, (void **)&fs
    );
    if (EFI_ERROR(status) || !fs || !fs->open_volume)
        return status ? status : 1;

    EFI_FILE_PROTOCOL *root = 0;
    status = fs->open_volume(fs, &root);
    if (EFI_ERROR(status) || !root || !root->open)
        return status ? status : 1;

    static const CHAR16 kernel_path[] = {
        '\\','A','N','G','O','S','3','2','.','E','L','F',0
    };
    EFI_FILE_PROTOCOL *kernel = 0;
    status = root->open(root, &kernel, kernel_path, EFI_FILE_MODE_READ, 0);
    root->close(root);
    if (EFI_ERROR(status) || !kernel || !kernel->get_info || !kernel->read)
        return status ? status : 1;

    uint8_t info_buffer[512];
    EFI_UINTN info_size = sizeof(info_buffer);
    status = kernel->get_info(kernel, &file_info_guid, &info_size, info_buffer);
    if (EFI_ERROR(status) || info_size < 16) {
        kernel->close(kernel);
        return status ? status : 1;
    }

    uint64_t file_size = *(const uint64_t *)(info_buffer + 8);
    if (!file_size || file_size > 64ULL * 1024ULL * 1024ULL) {
        kernel->close(kernel);
        return 1;
    }

    EFI_UINTN file_pages = (EFI_UINTN)((file_size + EFI_PAGE_SIZE - 1U) / EFI_PAGE_SIZE);
    uint64_t file_address = 0;
    status = allocate_pages_below(bs, file_pages, &file_address);
    if (EFI_ERROR(status)) {
        kernel->close(kernel);
        return status;
    }

    EFI_UINTN read_size = (EFI_UINTN)file_size;
    status = kernel->read(kernel, &read_size, (void *)(uintptr_t)file_address);
    kernel->close(kernel);
    if (EFI_ERROR(status) || read_size != file_size ||
        !elf32_validate_kernel((void *)(uintptr_t)file_address, read_size)) {
        bs->free_pages(file_address, file_pages);
        write_text(system_table, (const CHAR16[]){'I','A','-','3','2',' ','U','E','F','I',':',' ','i','n','v','a','l','i','d',' ','E','L','F','3','2',' ','k','e','r','n','e','l','.','\r','\n',0});
        return status ? status : 1;
    }

    const ELF32_HEADER *header = (const ELF32_HEADER *)(uintptr_t)file_address;
    uint32_t kernel_entry = header->entry;
    uint64_t kernel_allocation = 0;
    EFI_UINTN kernel_pages = 0;
    if (!allocate_kernel_segments(bs, (void *)(uintptr_t)file_address,
            header, &kernel_allocation, &kernel_pages)) {
        bs->free_pages(file_address, file_pages);
        write_text(system_table, (const CHAR16[]){'I','A','-','3','2',' ','U','E','F','I',':',' ','k','e','r','n','e','l',' ','s','e','g','m','e','n','t',' ','a','l','l','o','c','a','t','i','o','n',' ','f','a','i','l','e','d','.','\r','\n',0});
        return 1;
    }

    const ELF32_PROGRAM_HEADER *segments =
        (const ELF32_PROGRAM_HEADER *)((const uint8_t *)header +
            header->program_header_offset);
    uint32_t entry_header_address = 0;
    for (uint32_t i = 0; i < header->program_header_count; ++i) {
        if (segments[i].type != 1 ||
            segments[i].memory_size < sizeof(TOSAITHE_ENTRY_HEADER))
            continue;
        uint32_t candidate = segments[i].virtual_address;
        if (candidate < IA32_KERNEL_VIRTUAL_BASE ||
            candidate > 0xFFFFFFFFU - sizeof(TOSAITHE_ENTRY_HEADER))
            continue;
        TOSAITHE_ENTRY_HEADER *candidate_header =
            (TOSAITHE_ENTRY_HEADER *)(uintptr_t)segments[i].physical_address;
        if (candidate_header->signature == TOSAITHE_SIGNATURE) {
            entry_header_address = segments[i].physical_address;
            break;
        }
    }

    if (!entry_header_address) {
        bs->free_pages(file_address, file_pages);
        return 1;
    }

    TOSAITHE_ENTRY_HEADER *entry_header =
        (TOSAITHE_ENTRY_HEADER *)(uintptr_t)entry_header_address;
    uint32_t kernel_stack = entry_header->stack_ptr;
    if (entry_header->version < 1 ||
        entry_header->min_reqd_version > 1 ||
        kernel_stack < IA32_KERNEL_VIRTUAL_BASE ||
        (kernel_stack & 0xFU) ||
        kernel_entry < IA32_KERNEL_VIRTUAL_BASE) {
        bs->free_pages(file_address, file_pages);
        return 1;
    }

    if (!build_initial_page_tables(bs, (void *)(uintptr_t)file_address, header)) {
        bs->free_pages(file_address, file_pages);
        write_text(system_table, (const CHAR16[]){'I','A','-','3','2',' ','U','E','F','I',':',' ','p','a','g','e',' ','t','a','b','l','e',' ','c','o','n','s','t','r','u','c','t','i','o','n',' ','f','a','i','l','e','d','.','\r','\n',0});
        return 1;
    }

    bs->free_pages(file_address, file_pages);

    uint64_t efi_map_address = 0;
    status = allocate_pages_below(bs, EFI_MEMORY_BUFFER_PAGES, &efi_map_address);
    if (EFI_ERROR(status))
        return status;

    EFI_MEMORY_DESCRIPTOR *efi_map =
        (EFI_MEMORY_DESCRIPTOR *)(uintptr_t)efi_map_address;
    EFI_UINTN map_size = EFI_MEMORY_BUFFER_PAGES * EFI_PAGE_SIZE;
    EFI_UINTN map_key = 0;
    EFI_UINTN descriptor_size = 0;
    uint32_t descriptor_version = 0;

    for (uint32_t attempt = 0; attempt < 3; ++attempt) {
        map_size = EFI_MEMORY_BUFFER_PAGES * EFI_PAGE_SIZE;
        status = bs->get_memory_map(
            &map_size, efi_map, &map_key, &descriptor_size, &descriptor_version
        );
        if (EFI_ERROR(status))
            return status;

        build_loader_data(system_table, efi_map, map_size, descriptor_size);
        if (!loader_data.memmap_entries)
            return 1;

        status = bs->exit_boot_services(image_handle, map_key);
        if (!EFI_ERROR(status))
            break;
        if (status != EFI_INVALID_PARAMETER || attempt == 2)
            return status;
    }

    if (EFI_ERROR(status))
        return status;

    enter_kernel(
        (uint32_t)(uintptr_t)page_directory,
        kernel_entry,
        (uint32_t)(uintptr_t)&loader_data
    );
}
