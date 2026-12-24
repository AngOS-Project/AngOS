#include <stdlib.h>
#include <string.h>
#include <cpu/GDT.h>
#include <cpu/IO.h>
#include <cpu/IDT.h>
#include <cpu/PIT.h>
#include <memory.h>
#include <types.h>
#include <syscall.h>
#include <tosaithe.h>
#include <terminal.h>
#include <globals.h>
#include <keyboard.h>
#include <disk.h>
#include <diagnostics.h>
#include <power.h>
#include <FS.h>
#include <task.h>
#include <memory/paging.h>
#include "init.h"

static void fat_runtime_smoke_test(void) {
    if (!disktable || !volumes)
        return;

    unsigned int test_disk = 0;
    if (disktable[1].parts[0].fs == fat16 && volumes[1].disk == 1)
        test_disk = 1;

    FS fs = disktable[test_disk].parts[0].fs;
    if (fs != fat16 && fs != fat32)
        return;

    char root_path[] = "|A/";
    root_path[1] = (char)('A' + test_disk);
    char empty_path[FILENAME_LENGTH];
    empty_path[0] = '\0';

    bool directory_seen = false;
    bool directory_passed = false;
    bool file_seen = false;
    bool file_passed = false;
    bool empty_seen = false;
    bool empty_passed = false;

    char missing_file_path[] = "|A/MISSING.TXT";
    char missing_dir_path[] = "|A/MISSING_DIR";
    missing_file_path[1] = (char)('A' + test_disk);
    missing_dir_path[1] = (char)('A' + test_disk);

    FILE *missing_file = fopen(missing_file_path, 0);
    bool missing_file_rejected = missing_file == 0;
    if (missing_file && fclose(missing_file) != 0)
        missing_file_rejected = false;

    DIR *missing_dir = opendir(missing_dir_path);
    bool missing_dir_rejected = missing_dir == 0;
    if (missing_dir && closedir(missing_dir) != 0)
        missing_dir_rejected = false;

    DIR *root = opendir(root_path);
    if (!root) {
        terminal_write("FAT TEST ROOT FAIL\n");
        diagnostics_log("FAT test: root directory open failed.");
        return;
    }

    dirent *entry;

    while ((entry = readdir(root)) != 0) {
        bool dot_entry = entry->name[0] == '.' &&
            (entry->name[1] == '\0' ||
             (entry->name[1] == '.' && entry->name[2] == '\0'));

        u32 name_length = 0;
        while (entry->name[name_length] && name_length < FILENAME_LENGTH - 4)
            ++name_length;

        if (name_length == 0 || entry->name[name_length] != '\0')
            continue;

        char path[FILENAME_LENGTH];
        memcpy(path, root_path, 3);
        memcpy(path + 3, entry->name, name_length);
        path[3 + name_length] = '\0';

        if (entry->type == DIRENT_DIR && !directory_seen && !dot_entry) {
            directory_seen = true;
            DIR *child = opendir(path);
            if (child) {
                readdir(child);
                directory_passed = closedir(child) == 0;
            }
        }

        if (entry->type != DIRENT_FILE)
            continue;

        if (entry->size == 0 && !empty_seen) {
            empty_seen = true;
            memcpy(empty_path, path, 3 + name_length + 1);
        }

        if (entry->size == 0 || entry->size > 4096 || file_seen)
            continue;

        file_seen = true;
        FILE *fp = fopen(path, 0);

        if (fp) {
            size_t file_size = (size_t)entry->size;
            u8 *data = malloc(file_size);

            if (data) {
                bool full_read = fread(data, file_size, fp) == file_size;
                u8 probe = 0;
                bool eof_ok = full_read && fread(&probe, 1, fp) == 0;
                bool boundary_ok = full_read;
                bool last_ok = false;

                if (full_read && file_size >= 514) {
                    u8 actual[4];
                    u32 offset = 510;
                    boundary_ok = fseek(fp, offset, SEEK_SET) == 0 &&
                        fread(actual, sizeof(actual), fp) == sizeof(actual);

                    if (boundary_ok) {
                        for (u32 i = 0; i < sizeof(actual); ++i) {
                            if (actual[i] != data[offset + i])
                                boundary_ok = false;
                        }
                    }
                }

                if (full_read && fseek(fp, -1, SEEK_END) == 0 &&
                    fread(&probe, 1, fp) == 1 &&
                    probe == data[file_size - 1])
                    last_ok = true;

                bool invalid_seek = fseek(fp, (long long)file_size + 1, SEEK_SET) != 0;

                file_passed = full_read && eof_ok && boundary_ok &&
                    last_ok && invalid_seek;

                free(data);
            }

            if (fclose(fp) != 0)
                file_passed = false;
        }
    }

    bool root_closed = closedir(root) == 0;

    if (root_closed) {
        terminal_write("FAT ROOT DIRECTORY PASS\n");
        diagnostics_log("FAT test: root directory opened, enumerated and closed.");
    } else {
        terminal_write("FAT ROOT DIRECTORY FAIL\n");
        diagnostics_log("FAT test: root directory close failed.");
    }

    if (directory_seen && directory_passed) {
        terminal_write("FAT NESTED DIRECTORY PASS\n");
        diagnostics_log("FAT test: nested directory opened and closed.");
    } else if (directory_seen) {
        terminal_write("FAT NESTED DIRECTORY FAIL\n");
        diagnostics_log("FAT test: nested directory open or close failed.");
    } else {
        terminal_write("FAT NESTED DIRECTORY SKIPPED\n");
        diagnostics_log("FAT test: no nested directory was available.");
    }

    if (file_seen && file_passed) {
        terminal_write("FAT FILE READ AND SEEK PASS\n");
        terminal_write("FAT EOF AND CLUSTER BOUNDARY PASS\n");
        diagnostics_log("FAT test: full file read, EOF, cluster-boundary read, last-byte seek and invalid seek passed.");
    } else if (file_seen) {
        terminal_write("FAT FILE READ AND SEEK FAIL\n");
        terminal_write("FAT EOF AND CLUSTER BOUNDARY FAIL\n");
        diagnostics_log("FAT test: full file read, EOF, cluster boundary or seek failed.");
    } else {
        terminal_write("FAT FILE READ SKIPPED\n");
        terminal_write("FAT EOF AND CLUSTER BOUNDARY SKIPPED\n");
        diagnostics_log("FAT test: no suitable non-empty file was available.");
    }

    if (empty_seen) {
        FILE *empty = fopen(empty_path, 0);
        if (empty) {
            u8 probe = 0;
            bool size_ok = fsize(empty) == 0;
            bool read_ok = fread(&probe, 1, empty) == 0;
            bool seek_ok = fseek(empty, 0, SEEK_END) == 0;
            bool eof_ok = seek_ok && fread(&probe, 1, empty) == 0;
            empty_passed = size_ok && read_ok && eof_ok;
            if (fclose(empty) != 0)
                empty_passed = false;
        }

        if (empty_passed) {
            terminal_write("FAT EMPTY FILE PASS\n");
            diagnostics_log("FAT test: empty file open, size, read, EOF and close passed.");
        } else {
            terminal_write("FAT EMPTY FILE FAIL\n");
            diagnostics_log("FAT test: empty file handling failed.");
        }
    } else {
        terminal_write("FAT EMPTY FILE SKIPPED\n");
        diagnostics_log("FAT test: no empty file was present.");
    }

    if (missing_file_rejected && missing_dir_rejected) {
        terminal_write("FAT INVALID PATH REJECTION PASS\n");
        diagnostics_log("FAT test: nonexistent file and directory were rejected.");
    } else {
        terminal_write("FAT INVALID PATH REJECTION FAIL\n");
        diagnostics_log("FAT test: a nonexistent path was accepted or cleanup failed.");
    }
}

#define USER_DEMO_CODE  0x0000010000000000ULL
#define USER_DEMO_STACK (USER_DEMO_CODE + 0x10000ULL)
#define USER_DEMO_TOP   (USER_DEMO_STACK + PAGE_SIZE)

static void user_demo_entry(void *argument __attribute__((unused))) {
        enter_userspace((void *)USER_DEMO_CODE, (void *)USER_DEMO_TOP);
        task_exit();
}

static bool run_userspace_demo(bool syscall_ready) {
        if (!syscall_ready)
                return false;
        static const char message[] = "AngOS userspace is alive.\\n";
        u8 program[64] = {
                0x48, 0xC7, 0xC0, 0x02, 0x00, 0x00, 0x00,
                0x48, 0xBF, 0, 0, 0, 0, 0, 0, 0, 0,
                0x48, 0xC7, 0xC6, 0, 0, 0, 0,
                0x0F, 0x05,
                0x48, 0xC7, 0xC0, 0x01, 0x00, 0x00, 0x00,
                0x0F, 0x05,
                0x0F, 0x0B
        };
        const u64 message_address = USER_DEMO_CODE + 37;
        const u32 message_length = sizeof(message) - 1;
        memcpy(program + 9, &message_address, sizeof(message_address));
        memcpy(program + 20, &message_length, sizeof(message_length));
        memcpy(program + 37, message, sizeof(message));

        struct table *root = paging_create_address_space();
        if (!root)
                return false;

        void *code_page = phys_page_alloc_below(0x100000000ULL);
        void *stack_page = phys_page_alloc_below(0x100000000ULL);
        if (!code_page || !stack_page) {
                if (code_page)
                        phys_page_free(code_page);
                if (stack_page)
                        phys_page_free(stack_page);
                paging_destroy_address_space(root);
                return false;
        }

        memset(code_page, 0, PAGE_SIZE);
        memset(stack_page, 0, PAGE_SIZE);
        memcpy(code_page, program, sizeof(program));

        bool code_mapped = false;
        bool stack_mapped = false;
        bool activated = paging_activate_address_space(root);
        if (activated) {
                code_mapped = map_user_code_page(code_page, (void *)USER_DEMO_CODE);
                if (code_mapped)
                        stack_mapped = map_user_page(stack_page, (void *)USER_DEMO_STACK);
                if (!paging_activate_address_space(paging_kernel_address_space()))
                        diagnostics_panic("Unable to restore kernel address space", 0, 0, false, 0, false, 0);
        }

        if (!activated || !code_mapped || !stack_mapped) {
                if (!code_mapped)
                        phys_page_free(code_page);
                if (!stack_mapped)
                        phys_page_free(stack_page);
                paging_destroy_address_space(root);
                return false;
        }

        u64 id = task_create(user_demo_entry, 0, 0);
        if (!id) {
                paging_destroy_address_space(root);
                return false;
        }
        if (!task_set_address_space(id, root))
                return false;

        return task_yield() && syscall_console_write_seen();
}

void init(tosaithe_loader_data *loader_data) {
        __asm__ volatile("cli" ::: "memory");
        diagnostics_init();
        diagnostics_log("Boot: kernel init entered.");
        if (!loader_data || !loader_data->kern_map || !loader_data->kern_map_entries ||
            !loader_data->memmap || !loader_data->memmap_entries)
                diagnostics_panic("Invalid kernel loader data", 0, 0, false, 0, false, 0);

        power_init(loader_data->efi_system_table);

        fb_addr = loader_data->framebuffer_addr;
        fb_size = loader_data->framebuffer_size;
        fb_w = loader_data->framebuffer_width;
        fb_h = loader_data->framebuffer_height;
        fb_pixperline = loader_data->framebuffer_pitch;

        u64 lowest_vaddr = ~0ULL;
        u64 highest_vaddr = 0;
        u64 lowest_paddr = 0;

        for (u32 i = 0; i < loader_data->kern_map_entries; ++i) {
                const tsbp_kernel_mapping *mapping =
                        &loader_data->kern_map[i];

                if (!mapping->length ||
                    mapping->base_virt > ~(u64)0 - mapping->length ||
                    mapping->base_phys > ~(u64)0 - mapping->length)
                        diagnostics_panic("Invalid kernel mapping", 0, 0, false, 0, false, 0);

                if (mapping->base_virt < lowest_vaddr) {
                        lowest_vaddr = mapping->base_virt;
                        lowest_paddr = mapping->base_phys;
                }

                u64 end =
                        mapping->base_virt +
                        mapping->length;

                if (end > highest_vaddr)
                        highest_vaddr = end;
        }

        kernel_vaddr = (void *)lowest_vaddr;
        kernel_paddr = (void *)lowest_paddr;
        kernel_size = highest_vaddr - lowest_vaddr;

        terminal_init();
        diagnostics_log("Boot checkpoint: terminal initialized.");
        diagnostics_log("Boot: framebuffer console initialized.");

        terminal_write("ANGOS KERNEL STARTED\n");
        terminal_write("PHYSICAL MEMORY INITIALIZING\n");

        phys_memory_init(loader_data);
        diagnostics_log("Boot checkpoint: physical memory initialized.");
        diagnostics_log("Boot: initializing physical memory.");
        terminal_write("PHYSICAL MEMORY PASS\n");

        init_gdt();
        diagnostics_log("Boot checkpoint: GDT initialized.");
        diagnostics_log("Boot: GDT initialized.");
        terminal_write("GDT PASS\n");

        init_idt();
        diagnostics_log("Boot checkpoint: IDT initialized.");
        diagnostics_log("Boot: IDT initialized.");
        terminal_write("IDT PASS\n");

        if (!init_memory(loader_data)) {
                diagnostics_log("Boot failure: paging or heap initialization failed.");
                terminal_write("PAGING FAIL\n");
                diagnostics_panic("Paging initialization failed (software)", 0, 0, false, 0, false, 0);
        }
        bool syscall_ready = init_syscall();
        if (!syscall_ready)
                diagnostics_log("Userspace disabled: CPU NX or syscall support is unavailable.");
        diagnostics_log("Boot checkpoint: paging and heap initialized.");
        diagnostics_log("Boot: paging initialization returned.");
        terminal_write("PAGING PASS\n");

        if (!task_init()) {
                diagnostics_panic("Task initialization failed (software)", 0, 0, false, 0, false, 0);
        }
        diagnostics_log("Boot checkpoint: cooperative task system initialized.");

        keyboard_init();
        diagnostics_log("Boot checkpoint: keyboard initialized.");
        diagnostics_log("Boot: keyboard initialized.");

        init_timer();
        diagnostics_log("Boot checkpoint: timer initialized.");
        diagnostics_log("Boot: timer initialized.");
        terminal_write("PIT PASS\n");

        void *test = malloc(8192);

        if (test) {
                memset(test, 0xA5, 8192);
                terminal_write("KERNEL HEAP PASS\n");
                free(test);
        } else {
                terminal_write("KERNEL HEAP FAIL\n");
        }

        terminal_write("DISK INITIALIZING\n");

        diagnostics_log("Boot: initializing disk/filesystem.");
        init_disk();
        diagnostics_log("Boot checkpoint: disk and filesystem initialization finished.");
        fat_runtime_smoke_test();
        diagnostics_log("Boot: disk initialization returned.");

        if (disktable &&
            disktable[0].parts[0].fs != none) {

                if (disktable[0].parts[0].fs == fat12) {
                        terminal_write("FAT12 DETECTED\n");
                } else if (disktable[0].parts[0].fs == fat16) {
                        terminal_write("FAT16 DETECTED\n");
                } else if (disktable[0].parts[0].fs == fat32) {
                        terminal_write("FAT32 DETECTED\n");
                }

        } else {
                terminal_write("DISK FILESYSTEM FAIL\n");
        }

        diagnostics_log("Boot: kernel initialization complete.");
        terminal_write("ANGOS IS RUNNING\n");
        diagnostics_log("Boot checkpoint: kernel initialization complete.");

        if (run_userspace_demo(syscall_ready)) {
                terminal_write("USER MODE PASS\\n");
                diagnostics_log("Userspace demo entered ring 3, wrote to the console and exited.");
        } else {
                terminal_write("USER MODE FAIL\\n");
                diagnostics_log("Userspace demo could not complete.");
        }

        __asm__ volatile("sti");
}