#ifndef ANGOS_DIAGNOSTICS_H
#define ANGOS_DIAGNOSTICS_H

#include <types.h>

void diagnostics_init(void);
void diagnostics_log(const char *message);
void diagnostics_user_exception(
    const char *reason,
    u8 vector,
    const void *frame,
    bool has_error_code,
    u64 error_code,
    bool has_fault_address,
    u64 fault_address
);

__attribute__((noreturn))
void diagnostics_panic(
    const char *reason,
    u8 vector,
    const void *frame,
    bool has_error_code,
    u64 error_code,
    bool has_fault_address,
    u64 fault_address
);

u32 diagnostics_event_count(void);
u32 diagnostics_event_capacity(void);
bool diagnostics_get_event(u32 index, char *buffer, u32 capacity);
void diagnostics_clear_events(void);
bool diagnostics_is_initialized(void);
bool diagnostics_selftest(void);

#endif
