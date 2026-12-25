#include <power.h>

typedef struct {
    u64 signature;
    u32 revision;
    u32 header_size;
    u32 crc32;
    u32 reserved;
} efi_table_header;

typedef struct {
    efi_table_header header;
    void *firmware_vendor;
    u32 firmware_revision;
    u32 alignment;
    void *console_in_handle;
    void *con_in;
    void *console_out_handle;
    void *con_out;
    void *standard_error_handle;
    void *std_err;
    void *runtime_services;
} efi_system_table_prefix;

typedef void (__attribute__((ms_abi)) *efi_reset_system_fn)(
    u32 reset_type,
    u64 reset_status,
    u64 data_size,
    void *reset_data
);

typedef struct {
    efi_table_header header;
    void *reserved[10];
    efi_reset_system_fn reset_system;
} efi_runtime_services_prefix;

static efi_reset_system_fn reset_system;

void power_init(void *system_table) {
    reset_system = 0;

    if (!system_table)
        return;

    efi_system_table_prefix *table =
        (efi_system_table_prefix *)system_table;

    if (!table->runtime_services)
        return;

    efi_runtime_services_prefix *runtime =
        (efi_runtime_services_prefix *)table->runtime_services;

    reset_system = runtime->reset_system;
}

bool power_available(void) {
    return reset_system != 0;
}

__attribute__((noreturn))
void system_powerdown(void) {
    __asm__ volatile("cli" ::: "memory");

    if (reset_system)
        reset_system(2U, 0, 0, 0);

    for (;;)
        __asm__ volatile("cli; hlt" ::: "memory");
}
