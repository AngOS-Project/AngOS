#include <stdint.h>
#include <stddef.h>
#include "elf32.h"

typedef uint32_t EFI_STATUS;
typedef uint32_t EFI_UINTN;
typedef void *EFI_HANDLE;
typedef uint16_t CHAR16;

#define EFIAPI __attribute__((cdecl))
#define EFI_SUCCESS 0U
#define EFI_ERROR_BIT 0x80000000U
#define EFI_ERROR(status) (((status) & EFI_ERROR_BIT) != 0)
#define EFI_LOADER_DATA 2U
#define EFI_FILE_MODE_READ 1ULL
#define EFI_BUFFER_SIZE 512U

void *memcpy(void *destination, const void *source, uint32_t size)
{
    volatile uint8_t *out = (volatile uint8_t *)destination;
    const volatile uint8_t *in = (const volatile uint8_t *)source;

    for (uint32_t i = 0; i < size; ++i)
        out[i] = in[i];

    return destination;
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

typedef EFI_STATUS (EFIAPI *EFI_ALLOCATE_PAGES)(uint32_t, uint32_t, EFI_UINTN, uint64_t *);
typedef EFI_STATUS (EFIAPI *EFI_FREE_PAGES)(uint64_t, EFI_UINTN);
typedef EFI_STATUS (EFIAPI *EFI_GET_MEMORY_MAP)(EFI_UINTN *, void *, EFI_UINTN *, EFI_UINTN *, uint32_t *);
typedef EFI_STATUS (EFIAPI *EFI_EXIT_BOOT_SERVICES)(EFI_HANDLE, EFI_UINTN);
typedef EFI_STATUS (EFIAPI *EFI_HANDLE_PROTOCOL)(EFI_HANDLE, const EFI_GUID *, void **);
typedef EFI_STATUS (EFIAPI *EFI_ALLOCATE_POOL)(uint32_t, EFI_UINTN, void **);
typedef EFI_STATUS (EFIAPI *EFI_FREE_POOL)(void *);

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

_Static_assert(offsetof(EFI_BOOT_SERVICES, get_memory_map) == 40, "Invalid GetMemoryMap offset");
_Static_assert(offsetof(EFI_BOOT_SERVICES, exit_boot_services) == 128, "Invalid ExitBootServices offset");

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

_Static_assert(offsetof(EFI_SYSTEM_TABLE, boot_services) == 60, "Invalid boot services table offset");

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
    uint64_t image_size;
    uint32_t image_code_type;
    uint32_t image_data_type;
    void *unload;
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
    0x5B1B31A1, 0x9562, 0x11D2,
    {0x8E, 0x3F, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B}
};

static const EFI_GUID simple_fs_guid = {
    0x0964E5B22, 0x6459, 0x11D2,
    {0x8E, 0x39, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B}
};

static const EFI_GUID file_info_guid = {
    0x09576E92, 0x6D3F, 0x11D2,
    {0x8E, 0x39, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B}
};

static void write_text(EFI_SYSTEM_TABLE *system_table, const CHAR16 *message)
{
    if (system_table && system_table->console_out &&
        system_table->console_out->output_string)
        system_table->console_out->output_string(system_table->console_out, message);
}

static uint8_t serial_read(uint16_t port)
{
    uint8_t value;
    __asm__ volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static void serial_write_byte(uint16_t port, uint8_t value)
{
    __asm__ volatile("outb %0, %1" :: "a"(value), "Nd"(port));
}

static void serial_init(void)
{
    serial_write_byte(0x3F9, 0);
    serial_write_byte(0x3FB, 0x80);
    serial_write_byte(0x3F8, 3);
    serial_write_byte(0x3F9, 0);
    serial_write_byte(0x3FB, 3);
    serial_write_byte(0x3FA, 0xC7);
    serial_write_byte(0x3FC, 0x0B);
}

static void serial_write(const char *message)
{
    while (*message) {
        uint32_t timeout = 100000U;
        while (timeout-- && !(serial_read(0x3FD) & 0x20U))
            ;
        if (serial_read(0x3FD) & 0x20U)
            serial_write_byte(0x3F8, (uint8_t)*message);
        ++message;
    }
}

static void serial_hex32(uint32_t value)
{
    static const char digits[] = "0123456789ABCDEF";
    serial_write("0x");
    for (uint32_t i = 0; i < 8; ++i) {
        uint8_t digit = (uint8_t)((value >> ((7U - i) * 4U)) & 0xFU);
        uint32_t timeout = 100000U;
        while (timeout-- && !(serial_read(0x3FD) & 0x20U))
            ;
        if (serial_read(0x3FD) & 0x20U)
            serial_write_byte(0x3F8, (uint8_t)digits[digit]);
    }
    serial_write("\r\n");
}

static void write_hex32(EFI_SYSTEM_TABLE *system_table, uint32_t value)
{
    static const CHAR16 digits[] = {'0','1','2','3','4','5','6','7','8','9','A','B','C','D','E','F'};
    CHAR16 output[] = {'0','x','0','0','0','0','0','0','0','0',0,'\r','\n',0};
    for (uint32_t i = 0; i < 8; ++i)
        output[2 + i] = digits[(value >> ((7U - i) * 4U)) & 0xFU];
    write_text(system_table, output);
}



#define EFI_ALLOCATE_ANY_PAGES 0U
#define EFI_PAGE_SIZE 4096U
#define IA32_MAX_LOAD_SEGMENTS 128U

static void zero_memory(void *destination, uint32_t size)
{
    volatile uint8_t *out = (volatile uint8_t *)destination;
    for (uint32_t i = 0; i < size; ++i)
        out[i] = 0;
}

#include "handoff.h"

static EFI_STATUS load_elf32_segments(
    EFI_SYSTEM_TABLE *system_table,
    EFI_BOOT_SERVICES *bs,
    const void *file_data,
    const ELF32_HEADER *header,
    IA32_HANDOFF *handoff
)
{
    if (!bs->allocate_pages || !bs->free_pages ||
        header->program_header_count > IA32_MAX_LOAD_SEGMENTS)
        return 1;

    uint64_t allocated_bases[IA32_MAX_LOAD_SEGMENTS];
    EFI_UINTN allocated_pages[IA32_MAX_LOAD_SEGMENTS];
    uint32_t allocated_count = 0;
    uint32_t mapping_index = 0;
    EFI_STATUS failure_status = 1;
    const ELF32_PROGRAM_HEADER *segments =
        (const ELF32_PROGRAM_HEADER *)((const uint8_t *)file_data +
            header->program_header_offset);

    for (uint32_t i = 0; i < header->program_header_count; ++i) {
        const ELF32_PROGRAM_HEADER *segment = &segments[i];
        if (segment->type != 1)
            continue;
        if (mapping_index >= handoff->loader.kern_map_entries)
            goto fail;

        uint64_t offset = (uint64_t)segment->physical_address &
            ((uint64_t)EFI_PAGE_SIZE - 1U);
        uint64_t span = offset + segment->memory_size;
        EFI_UINTN pages = (EFI_UINTN)((span + EFI_PAGE_SIZE - 1U) / EFI_PAGE_SIZE);
        uint64_t address = 0xBFFFFFFFULL;

        EFI_STATUS status = bs->allocate_pages(
            1U, EFI_LOADER_DATA, pages, &address
        );
        if (EFI_ERROR(status)) {
            failure_status = status;
            write_text(system_table, (const CHAR16[]){'I','A','3','2',' ','s','e','g',' ','a','l','l','o','c',' ','s','t','a','t','u','s',' ',0});
            write_hex32(system_table, status);
            goto fail;
        }

        uint64_t physical_address = address + offset;
        if (physical_address >= 0xC0000000ULL ||
            segment->memory_size > 0xC0000000ULL - physical_address) {
            bs->free_pages(address, pages);
            goto fail;
        }

        allocated_bases[allocated_count] = address;
        allocated_pages[allocated_count] = pages;
        ++allocated_count;

        tsbp_kernel_mapping *mapping = &handoff->mappings[mapping_index++];
        mapping->base_phys = (uintptr_t)physical_address;

        uint8_t *destination = (uint8_t *)(uintptr_t)physical_address;
        memcpy(destination,
            (const uint8_t *)file_data + segment->offset,
            segment->file_size);
        zero_memory(destination + segment->file_size,
            segment->memory_size - segment->file_size);
    }

    if (!allocated_count || !ia32_build_paging(handoff))
        goto fail;

    return EFI_SUCCESS;

fail:
    while (allocated_count) {
        --allocated_count;
        bs->free_pages(allocated_bases[allocated_count],
            allocated_pages[allocated_count]);
    }
    return failure_status;
}

EFI_STATUS EFIAPI EfiMain(EFI_HANDLE image_handle, EFI_SYSTEM_TABLE *system_table)
{
    serial_init();
    serial_write("IA32: loader entered\r\n");
    if (!system_table || !system_table->boot_services ||
        !system_table->boot_services->handle_protocol ||
        !system_table->boot_services->allocate_pool ||
        !system_table->boot_services->free_pool ||
        !system_table->boot_services->allocate_pages ||
        !system_table->boot_services->free_pages ||
        !system_table->boot_services->get_memory_map ||
        !system_table->boot_services->exit_boot_services)
        return 1;

    EFI_BOOT_SERVICES *bs = system_table->boot_services;
    EFI_LOADED_IMAGE_PROTOCOL *loaded_image = 0;
    EFI_STATUS status = bs->handle_protocol(
        image_handle, &loaded_image_guid, (void **)&loaded_image
    );

    if (EFI_ERROR(status) || !loaded_image || !loaded_image->device_handle) {
        write_text(system_table, (const CHAR16[]){'I','A','-','3','2',' ','U','E','F','I',':',' ','l','o','a','d','e','d',' ','i','m','a','g','e',' ','u','n','a','v','a','i','l','a','b','l','e','.','\r','\n',0});
        return status ? status : 1;
    }

    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *fs = 0;
    status = bs->handle_protocol(
        loaded_image->device_handle, &simple_fs_guid, (void **)&fs
    );

    if (EFI_ERROR(status) || !fs || !fs->open_volume) {
        write_text(system_table, (const CHAR16[]){'I','A','-','3','2',' ','U','E','F','I',':',' ','f','i','l','e',' ','s','y','s','t','e','m',' ','u','n','a','v','a','i','l','a','b','l','e','.','\r','\n',0});
        return status ? status : 1;
    }

    EFI_FILE_PROTOCOL *root = 0;
    status = fs->open_volume(fs, &root);
    if (EFI_ERROR(status) || !root || !root->open) {
        write_text(system_table, (const CHAR16[]){'I','A','-','3','2',' ','U','E','F','I',':',' ','c','o','u','l','d',' ','n','o','t',' ','o','p','e','n',' ','v','o','l','u','m','e','.','\r','\n',0});
        return status ? status : 1;
    }

    static const CHAR16 kernel_path[] = {
        '\\','A','n','g','O','S','-','I','A','3','2','.','e','l','f',0
    };

    EFI_FILE_PROTOCOL *kernel = 0;
    status = root->open(root, &kernel, kernel_path, EFI_FILE_MODE_READ, 0);
    root->close(root);

    if (EFI_ERROR(status) || !kernel || !kernel->get_info || !kernel->read) {
        write_text(system_table, (const CHAR16[]){'I','A','-','3','2',' ','U','E','F','I',':',' ','A','n','g','O','S','-','I','A','3','2','.','e','l','f',' ','n','o','t',' ','f','o','u','n','d','.','\r','\n',0});
        return status ? status : 1;
    }

    uint8_t info_buffer[EFI_BUFFER_SIZE];
    EFI_UINTN info_size = sizeof(info_buffer);
    status = kernel->get_info(kernel, &file_info_guid, &info_size, info_buffer);

    if (EFI_ERROR(status) || info_size < 16) {
        kernel->close(kernel);
        write_text(system_table, (const CHAR16[]){'I','A','-','3','2',' ','U','E','F','I',':',' ','k','e','r','n','e','l',' ','f','i','l','e',' ','i','n','f','o',' ','f','a','i','l','e','d','.','\r','\n',0});
        return status ? status : 1;
    }

    uint64_t file_size = *(const uint64_t *)(info_buffer + 8);
    if (!file_size || file_size > 0xFFFFFFFFU) {
        kernel->close(kernel);
        return 1;
    }

    void *file_data = 0;
    status = bs->allocate_pool(EFI_LOADER_DATA, (EFI_UINTN)file_size, &file_data);
    if (EFI_ERROR(status) || !file_data) {
        kernel->close(kernel);
        return status ? status : 1;
    }

    EFI_UINTN read_size = (EFI_UINTN)file_size;
    status = kernel->read(kernel, &read_size, file_data);
    kernel->close(kernel);

    if (EFI_ERROR(status) || read_size != file_size ||
        !elf32_validate_kernel(file_data, read_size)) {
        bs->free_pool(file_data);
        write_text(system_table, (const CHAR16[]){'I','A','-','3','2',' ','U','E','F','I',':',' ','i','n','v','a','l','i','d',' ','E','L','F','3','2',' ','k','e','r','n','e','l','.','\r','\n',0});
        return status ? status : 1;
    }

    serial_write("IA32: kernel file validated\r\n");
    IA32_HANDOFF *handoff = 0;
    const ELF32_HEADER *header = (const ELF32_HEADER *)file_data;
    if (!ia32_prepare_handoff(bs, header, file_data, &handoff)) {
        bs->free_pool(file_data);
        write_text(system_table, (const CHAR16[]){'I','A','-','3','2',':',' ','h','a','n','d','o','f','f',' ','s','e','t','u','p',' ','f','a','i','l','e','d','.','\r','\n',0});
        return 1;
    }

    serial_write("IA32: handoff prepared\r\n");
    uint32_t entry = header->entry;
    EFI_STATUS load_status = load_elf32_segments(system_table, bs, file_data, header, handoff);
    bs->free_pool(file_data);
    if (!EFI_ERROR(load_status) && load_status == EFI_SUCCESS)
        serial_write("IA32: kernel segments loaded and paging built\r\n");

    if (EFI_ERROR(load_status) || load_status != EFI_SUCCESS) {
        bs->free_pages((uint64_t)(uintptr_t)handoff,
            IA32_HANDOFF_BYTES / EFI_PAGE_SIZE);
        write_text(system_table, (const CHAR16[]){'I','A','-','3','2',':',' ','s','e','g','m','e','n','t',' ','l','o','a','d',' ','s','t','a','t','u','s',':',' ',0});
        write_hex32(system_table, load_status);
        return load_status;
    }

    write_text(system_table, (const CHAR16[]){'I','A','-','3','2',':',' ','e','x','i','t','i','n','g',' ','b','o','o','t',' ','s','e','r','v','i','c','e','s','.','\r','\n',0});
    status = ia32_exit_boot_services(image_handle, bs, handoff);
    if (status != EFI_SUCCESS) {
        write_text(system_table, (const CHAR16[]){'I','A','-','3','2',':',' ','E','x','i','t','B','o','o','t','S','e','r','v','i','c','e','s',' ','f','a','i','l','e','d',':',' ',0});
        write_hex32(system_table, status);
        serial_write("IA32: ExitBootServices failed ");
        serial_hex32(status);
        return status;
    }

    serial_write("IA32: ExitBootServices passed\r\n");
    serial_write("IA32: entering trampoline\r\n");
    ia32_enter_kernel(handoff, entry);
}
