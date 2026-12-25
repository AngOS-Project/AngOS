#include <stdint.h>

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

typedef EFI_STATUS (EFIAPI *EFI_HANDLE_PROTOCOL)(EFI_HANDLE, const EFI_GUID *, void **);
typedef EFI_STATUS (EFIAPI *EFI_ALLOCATE_POOL)(uint32_t, EFI_UINTN, void **);
typedef EFI_STATUS (EFIAPI *EFI_FREE_POOL)(void *);

typedef struct {
    EFI_TABLE_HEADER header;
    void *raise_tpl;
    void *restore_tpl;
    void *allocate_pages;
    void *free_pages;
    void *get_memory_map;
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
} EFI_BOOT_SERVICES;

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

typedef struct {
    uint8_t ident[16];
    uint16_t type;
    uint16_t machine;
    uint32_t version;
    uint32_t entry;
    uint32_t program_header_offset;
    uint32_t section_header_offset;
    uint32_t flags;
    uint16_t header_size;
    uint16_t program_header_size;
    uint16_t program_header_count;
    uint16_t section_header_size;
    uint16_t section_header_count;
    uint16_t section_name_index;
} ELF32_HEADER;

typedef struct {
    uint32_t type;
    uint32_t offset;
    uint32_t virtual_address;
    uint32_t physical_address;
    uint32_t file_size;
    uint32_t memory_size;
    uint32_t flags;
    uint32_t alignment;
} ELF32_PROGRAM_HEADER;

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

static int validate_elf32(const void *data, EFI_UINTN size)
{
    if (size < sizeof(ELF32_HEADER))
        return 0;

    const ELF32_HEADER *header = (const ELF32_HEADER *)data;
    if (header->ident[0] != 0x7F || header->ident[1] != 'E' ||
        header->ident[2] != 'L' || header->ident[3] != 'F' ||
        header->ident[4] != 1 || header->ident[5] != 1 ||
        header->ident[6] != 1 || header->type != 2 ||
        header->machine != 3 || header->version != 1 ||
        header->header_size != sizeof(ELF32_HEADER) ||
        header->program_header_size != sizeof(ELF32_PROGRAM_HEADER) ||
        !header->program_header_count || header->entry < 0xC0000000U)
        return 0;

    uint64_t table_end = (uint64_t)header->program_header_offset +
        (uint64_t)header->program_header_size * header->program_header_count;

    if (table_end > size)
        return 0;

    const ELF32_PROGRAM_HEADER *program_headers =
        (const ELF32_PROGRAM_HEADER *)((const uint8_t *)data + header->program_header_offset);
    uint32_t loadable_segments = 0;
    int entry_is_executable = 0;

    for (uint32_t i = 0; i < header->program_header_count; ++i) {
        const ELF32_PROGRAM_HEADER *segment = &program_headers[i];

        if (segment->type != 1)
            continue;

        if (segment->file_size > segment->memory_size ||
            (uint64_t)segment->offset + segment->file_size > size ||
            (uint64_t)segment->physical_address + segment->memory_size > 0x100000000ULL ||
            (uint64_t)segment->virtual_address + segment->memory_size > 0x100000000ULL ||
            (segment->virtual_address & 0xFFFU) != (segment->physical_address & 0xFFFU))
            return 0;

        if ((segment->flags & 1U) &&
            header->entry >= segment->virtual_address &&
            (uint64_t)header->entry < (uint64_t)segment->virtual_address + segment->memory_size)
            entry_is_executable = 1;

        ++loadable_segments;
    }

    return loadable_segments != 0 && entry_is_executable;
}

EFI_STATUS EFIAPI EfiMain(EFI_HANDLE image_handle, EFI_SYSTEM_TABLE *system_table)
{
    if (!system_table || !system_table->boot_services ||
        !system_table->boot_services->handle_protocol ||
        !system_table->boot_services->allocate_pool)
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
        !validate_elf32(file_data, read_size)) {
        bs->free_pool(file_data);
        write_text(system_table, (const CHAR16[]){'I','A','-','3','2',' ','U','E','F','I',':',' ','i','n','v','a','l','i','d',' ','E','L','F','3','2',' ','k','e','r','n','e','l','.','\r','\n',0});
        return status ? status : 1;
    }

    bs->free_pool(file_data);
    write_text(system_table, (const CHAR16[]){'I','A','-','3','2',' ','U','E','F','I',':',' ','E','L','F','3','2',' ','k','e','r','n','e','l',' ','v','a','l','i','d','a','t','e','d','.','\r','\n',0});
    return EFI_SUCCESS;
}
