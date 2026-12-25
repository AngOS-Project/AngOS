#include <stdint.h>

typedef uint32_t EFI_STATUS;
typedef uint32_t EFI_UINTN;
typedef void *EFI_HANDLE;
typedef uint16_t CHAR16;

#define EFIAPI __attribute__((cdecl))

typedef struct {
    uint64_t signature;
    uint32_t revision;
    uint32_t header_size;
    uint32_t crc32;
    uint32_t reserved;
} EFI_TABLE_HEADER;

typedef struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL;
typedef EFI_STATUS (EFIAPI *EFI_TEXT_RESET)(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *, uint8_t);
typedef EFI_STATUS (EFIAPI *EFI_TEXT_STRING)(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *, const CHAR16 *);

struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL {
    EFI_TEXT_RESET reset;
    EFI_TEXT_STRING output_string;
};

typedef struct {
    EFI_TABLE_HEADER header;
    CHAR16 *firmware_vendor;
    uint32_t firmware_revision;
    EFI_HANDLE console_in_handle;
    void *console_in;
    EFI_HANDLE console_out_handle;
    EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *console_out;
    EFI_HANDLE standard_error_handle;
    EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *standard_error;
    void *runtime_services;
    void *boot_services;
    EFI_UINTN number_of_table_entries;
    void *configuration_table;
} EFI_SYSTEM_TABLE;

EFI_STATUS EFIAPI EfiMain(EFI_HANDLE image_handle, EFI_SYSTEM_TABLE *system_table)
{
    (void)image_handle;

    if (!system_table || !system_table->console_out ||
        !system_table->console_out->output_string)
        return 1;

    static const CHAR16 message[] = {
        'A','n','g','O','S',' ','I','A','-','3','2',' ',
        'U','E','F','I',' ','l','o','a','d','e','r',' ',
        's','t','a','r','t','e','d','.','\r','\n',0
    };

    system_table->console_out->output_string(
        system_table->console_out,
        message
    );

    return 0;
}
