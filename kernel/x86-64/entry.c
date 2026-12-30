static const char *shell_normalize_command(const char *command);
static void shell_help(const char *topic);

#include <keyboard.h>
#include <terminal.h>
#include <arch/x86/io.h>
#include <disk.h>
#include <stdio.h>
#include <FS.h>
#include <stdlib.h>
#include <string.h>
#include <memory.h>
#include <diagnostics.h>
#include <power.h>
#include <process.h>
#include <task.h>
#include <syscall.h>
#include <vfs.h>
#include <elf64.h>
#include "../fs/FAT.h"

static int strcmp_local(
    const char *s1,
    const char *s2
) {
    while (*s1 && (*s1 == *s2)) {
        s1++;
        s2++;
    }

    return *(const unsigned char *)s1 -
           *(const unsigned char *)s2;
}

static void print_u64_decimal(u64 value) {
    char buf[21];
    int i = 20;

    buf[i] = '\0';

    if (value == 0) {
        terminal_write("0");
        return;
    }

    while (value > 0 && i > 0) {
        buf[--i] =
            '0' + (value % 10);
        value /= 10;
    }

    terminal_write(&buf[i]);
}

static char hex_digit(u8 value) {
    return value < 10
        ? ('0' + value)
        : ('A' + value - 10);
}

static void print_u8_hex(u8 value) {
    char buf[3];

    buf[0] =
        hex_digit((value >> 4) & 0x0F);

    buf[1] =
        hex_digit(value & 0x0F);

    buf[2] = '\0';

    terminal_write(buf);
}

static bool starts_with_local(
    const char *s,
    const char *prefix
) {
    while (*prefix) {
        if (*s != *prefix)
            return false;

        ++s;
        ++prefix;
    }

    return true;
}

static const char *strchr_local(const char *s, int c) {
    if (!s)
        return 0;

    for (;;) {
        if (*s == (char)c)
            return s;

        if (*s == '\0')
            return 0;

        ++s;
    }
}

static char shell_current_directory[120];

static bool shell_resolve_path(
    const char *input,
    char *output,
    size_t capacity
) {
    if (!input || !output || capacity < 4)
        return false;

    char combined[256];
    size_t length = 0;
    bool absolute = input[0] == '/' || input[0] == '\\';

    if (!absolute && shell_current_directory[0]) {
        while (shell_current_directory[length]) {
            if (length >= sizeof(combined) - 2)
                return false;
            combined[length] = shell_current_directory[length];
            ++length;
        }
        if (input[0] && length)
            combined[length++] = '/';
    }

    size_t i = 0;
    while (input[i]) {
        if (length >= sizeof(combined) - 1)
            return false;
        combined[length++] = input[i++];
    }
    combined[length] = '\0';

    size_t segment_starts[64];
    size_t segment_count = 0;
    size_t out = 3;
    output[0] = '|';
    output[1] = 'A';
    output[2] = '/';

    i = 0;
    while (i < length) {
        while (combined[i] == '/' || combined[i] == '\\')
            ++i;
        size_t start = i;
        while (combined[i] && combined[i] != '/' && combined[i] != '\\')
            ++i;
        size_t segment_length = i - start;
        if (!segment_length)
            continue;
        if (segment_length == 1 && combined[start] == '.')
            continue;
        if (segment_length == 2 && combined[start] == '.' &&
            combined[start + 1] == '.') {
            if (segment_count) {
                out = segment_starts[--segment_count];
            }
            continue;
        }
        size_t separator = out > 3 ? 1 : 0;
        if (segment_count >= sizeof(segment_starts) / sizeof(segment_starts[0]) ||
            out + separator + segment_length >= capacity)
            return false;
        segment_starts[segment_count++] = out;
        if (out > 3)
            output[out++] = '/';
        for (size_t j = 0; j < segment_length; ++j) {
            char ch = combined[start + j];
            if ((u8)ch < 32 || ch == ':' || ch == '|')
                return false;
            output[out++] = ch;
        }
    }
    output[out] = '\0';
    return true;
}

static void shell_change_directory(const char *argument) {
    if (!argument)
        argument = "";
    while (*argument == ' ' || *argument == '\t')
        ++argument;
    size_t length = 0;
    while (argument[length] && argument[length] != ' ' &&
           argument[length] != '\t')
        ++length;
    const char *tail = argument + length;
    while (*tail == ' ' || *tail == '\t')
        ++tail;
    if (*tail || length >= 128) {
        terminal_write("cd: expected one directory path\n");
        return;
    }
    char requested[128];
    memcpy(requested, argument, length);
    requested[length] = '\0';
    char target[128];
    if (!shell_resolve_path(requested, target, sizeof(target))) {
        terminal_write("cd: invalid or overly long path\n");
        return;
    }
    DIR *directory = opendir(target);
    if (!directory) {
        terminal_write("cd: directory not found\n");
        return;
    }
    closedir(directory);
    size_t target_length = 0;
    while (target[3 + target_length])
        ++target_length;
    if (target_length >= sizeof(shell_current_directory)) {
        terminal_write("cd: path is too long\n");
        return;
    }
    memcpy(shell_current_directory, target + 3, target_length + 1);
    terminal_write("cd: ");
    terminal_write(shell_current_directory[0] ? shell_current_directory : "/");
    terminal_write("\n");
}

static void shell_ls(
    const char *argument
) {
    char path[128];
    if (!shell_resolve_path(argument, path, sizeof(path))) {
        terminal_write("list: invalid or overly long path\\n");
        return;
    }

    DIR *dir =
        opendir(path);

    if (!dir) {
        terminal_write(
            "list: unable to open directory\n"
        );
        return;
    }

    dirent *entry;

    while ((entry = readdir(dir)) != 0) {
        terminal_write(entry->name);

        if (entry->type == DIRENT_DIR)
            terminal_write("/");

        terminal_write("\n");
    }

    if (dir->reserved == DIR_STATE_ERROR) {
        terminal_write("list: directory scan failed because disk reading failed.\n");
        closedir(dir);
        return;
    }
    closedir(dir);
}

static void shell_stat(
    const char *argument
) {
    if (!argument || argument[0] == '\0') {
        terminal_write(
            "status: missing path\n"
        );
        return;
    }

    char path[128];
    if (!shell_resolve_path(argument, path, sizeof(path))) {
        terminal_write("status: invalid or overly long path\\n");
        return;
    }

    terminal_write("Name: ");
    terminal_write(argument);
    terminal_write("\n");

    FILE *fp = fopen(path, 0);

    if (fp) {
        terminal_write(
            "Type: File\n"
        );

        terminal_write(
            "Size: "
        );

        print_u64_decimal(
            fp->size
        );

        terminal_write(
            " bytes\n"
        );

        fclose(fp);
        return;
    }

    DIR *dir = opendir(path);

    if (dir) {
        terminal_write(
            "Type: Directory\n"
        );

        closedir(dir);
        return;
    }

    terminal_write(
        "status: path not found\n"
    );
}

static bool shell_make_fat83(
    const char *input,
    char output[11]
) {
    if (!input || !*input)
        return false;

    for (u32 i = 0; i < 11; ++i)
        output[i] = ' ';

    u32 base = 0;
    u32 ext = 0;
    bool dot = false;

    for (u32 i = 0; input[i]; ++i) {
        char c = input[i];

        if (c == '/')
            return false;

        if (c == '.') {
            if (dot)
                return false;

            dot = true;
            continue;
        }

        if (c < 32 || c == ' ')
            return false;

        if (c >= 'a' && c <= 'z')
            c -= 'a' - 'A';

        if (!dot) {
            if (base >= 8)
                return false;

            output[base++] = c;
        } else {
            if (ext >= 3)
                return false;

            output[8 + ext++] = c;
        }
    }

    return base > 0;
}

static void shell_nw(const char *argument) {
    if (!argument || !argument[0]) {
        terminal_write("new: FAIL - missing filename\n");
        return;
    }

    u32 length = 0;
    while (argument[length]) {
        if (length >= 12 || argument[length] == '/' || argument[length] == '\\') {
            terminal_write("new: FAIL - filename must be a root-directory 8.3 name\n");
            return;
        }
        ++length;
    }

    char fat_name[11];
    if (!shell_make_fat83(argument, fat_name)) {
        terminal_write("new: FAIL - invalid 8.3 filename\n");
        return;
    }

    char path[128];
    if (!shell_resolve_path(argument, path, sizeof(path))) {
        terminal_write("new: invalid or overly long path\\n");
        return;
    }

    FILE *existing = fopen(path, FOPEN_READ);
    if (existing) {
        fclose(existing);
        terminal_write("new: FAIL - file already exists\n");
        return;
    }

    DIR *directory = opendir(path);
    if (directory) {
        closedir(directory);
        terminal_write("new: FAIL - a directory already has that name\n");
        return;
    }

    FILE *created = fopen(path, FOPEN_WRITE | FOPEN_CREATE);
    if (!created) {
        terminal_write("new: FAIL - native filesystem could not create the file\n");
        return;
    }

    if (fclose(created) != 0) {
        terminal_write("new: FAIL - file could not be committed to disk\n");
        return;
    }

    FILE *verify = fopen(path, FOPEN_READ);
    if (!verify) {
        terminal_write("new: FAIL - created file could not be reopened\n");
        return;
    }

    bool valid = fsize(verify) == 0;
    int close_result = fclose(verify);

    if (!valid || close_result != 0) {
        terminal_write("new: FAIL - empty-file verification failed\n");
        return;
    }

    terminal_write("new: PASS - created ");
    terminal_write(argument);
    terminal_write("\n");
}
static void shell_ec(const char *argument) {
    if (!argument || !argument[0]) {
        terminal_write("\n");
        return;
    }

    terminal_write(argument);
    terminal_write("\n");
}

static void shell_rm(const char *argument) {
    if (!argument) {
        shell_help("rm");
        return;
    }

    while (*argument == ' ' || *argument == '\t')
        ++argument;

    bool quoted = *argument == '"';
    if (quoted)
        ++argument;

    char filename[125];
    u32 length = 0;

    while (*argument && (quoted ? *argument != '"' :
           (*argument != ' ' && *argument != '\t'))) {
        if (length >= sizeof(filename) - 1) {
            terminal_write("remove: path is too long\n");
            return;
        }

        if ((u8)*argument < 32) {
            terminal_write("remove: path contains an invalid character\n");
            return;
        }

        filename[length++] = *argument++;
    }

    if (quoted) {
        if (*argument != '"') {
            terminal_write("remove: missing closing quotation mark\n");
            return;
        }
        ++argument;
    }

    if (length == 0) {
        shell_help("rm");
        return;
    }

    filename[length] = '\0';

    while (*argument == ' ' || *argument == '\t')
        ++argument;

    if (*argument) {
        shell_help("rm");
        return;
    }

    char path[128];
    if (!shell_resolve_path(filename, path, sizeof(path))) {
        terminal_write("remove: invalid or overly long path\\n");
        return;
    }

    int result = fremove(path);

    switch (result) {
        case FREMOVE_OK:
            terminal_write("remove: PASS - removed ");
            terminal_write(filename);
            terminal_write("\n");
            break;
        case FREMOVE_NOT_FOUND:
            terminal_write("remove: file not found\n");
            break;
        case FREMOVE_INVALID:
            terminal_write("remove: invalid path; check the filename and directory path\n");
            break;
        case FREMOVE_READ_ONLY:
            terminal_write("remove: this file is marked read-only\n");
            break;
        case FREMOVE_CLEANUP_ERROR:
            terminal_write("remove: entry removed, but cluster cleanup failed\n");
            terminal_write("remove: inspect the filesystem before continuing\n");
            break;
        case FREMOVE_NOT_FILE:
            terminal_write("remove: the target is a directory, not a file\n");
            break;
        case FREMOVE_BUSY:
            terminal_write("remove: close the file before deleting it\n");
            break;
        case FREMOVE_IO_ERROR:
        default:
            terminal_write("remove: filesystem read, write or verification failed\n");
            terminal_write("remove: inspect the filesystem before continuing\n");
            break;
    }
}


static void shell_newdirectory(const char *argument) {
    if (!argument) {
        shell_help("nwd");
        return;
    }

    while (*argument == ' ' || *argument == '\t')
        ++argument;

    char directory_name[124];
    u32 length = 0;

    while (*argument && *argument != ' ' && *argument != '\t') {
        if (length >= sizeof(directory_name) - 1) {
            terminal_write("newdirectory: directory path is too long\n");
            return;
        }

        if ((u8)*argument < 32) {
            terminal_write("newdirectory: directory path contains an invalid character\n");
            return;
        }

        directory_name[length++] = *argument++;
    }

    if (length == 0) {
        shell_help("nwd");
        return;
    }

    directory_name[length] = '\0';

    while (*argument == ' ' || *argument == '\t')
        ++argument;

    if (*argument) {
        shell_help("nwd");
        return;
    }

    char path[128];
    if (!shell_resolve_path(directory_name, path, sizeof(path))) {
        terminal_write("newdirectory: invalid or overly long path\\n");
        return;
    }

    int result = fnewdirectory(path);

    switch (result) {
        case FNEWDIRECTORY_OK:
            terminal_write("newdirectory: PASS - created ");
            terminal_write(directory_name);
            terminal_write("\n");
            break;
        case FNEWDIRECTORY_EXISTS:
            terminal_write("newdirectory: a file or directory already has that name\n");
            break;
        case FNEWDIRECTORY_NO_SPACE:
            terminal_write("newdirectory: not enough free space for the directory\n");
            break;
        case FNEWDIRECTORY_INVALID:
            terminal_write("newdirectory: invalid name or parent directory; use FAT 8.3 names\n");
            break;
        case FNEWDIRECTORY_IO_ERROR:
        default:
            terminal_write("newdirectory: filesystem read or write failed\n");
            break;
    }
}


static void shell_removedirectory(const char *argument) {
    if (!argument) {
        shell_help("rm");
        return;
    }

    while (*argument == ' ' || *argument == '\t')
        ++argument;

    bool quoted = *argument == '"';
    if (quoted)
        ++argument;

    char directory_name[125];
    u32 length = 0;

    while (*argument && (quoted ? *argument != '"' :
           (*argument != ' ' && *argument != '\t'))) {
        if (length >= sizeof(directory_name) - 1) {
            terminal_write("removedirectory: directory path is too long\n");
            return;
        }

        if ((u8)*argument < 32) {
            terminal_write("removedirectory: invalid directory path\n");
            return;
        }

        directory_name[length++] = *argument++;
    }

    if (quoted) {
        if (*argument != '"') {
            terminal_write("removedirectory: missing closing quotation mark\n");
            return;
        }
        ++argument;
    }

    if (length == 0) {
        shell_help("rm");
        return;
    }

    directory_name[length] = '\0';

    while (*argument == ' ' || *argument == '\t')
        ++argument;

    if (*argument) {
        shell_help("rm");
        return;
    }

    char path[128];
    if (!shell_resolve_path(directory_name, path, sizeof(path))) {
        terminal_write("removedirectory: invalid or overly long path\\n");
        return;
    }

    int result = fremovedirectory(path);

    switch (result) {
        case FREMOVEDIRECTORY_OK:
            terminal_write("removedirectory: PASS - removed ");
            terminal_write(directory_name);
            terminal_write("\n");
            break;
        case FREMOVEDIRECTORY_NOT_FOUND:
            terminal_write("removedirectory: directory not found\n");
            break;
        case FREMOVEDIRECTORY_INVALID:
            terminal_write("removedirectory: invalid path; the root cannot be removed\n");
            break;
        case FREMOVEDIRECTORY_READ_ONLY:
            terminal_write("removedirectory: directory is marked read-only\n");
            break;
        case FREMOVEDIRECTORY_NOT_DIR:
            terminal_write("removedirectory: target is not a directory\n");
            break;
        case FREMOVEDIRECTORY_NOT_EMPTY:
            terminal_write("removedirectory: directory is not empty\n");
            break;
        case FREMOVEDIRECTORY_BUSY:
            terminal_write("removedirectory: close the directory before removing it\n");
            break;
        case FREMOVEDIRECTORY_CLEANUP_ERROR:
            terminal_write("removedirectory: entry removed, but cluster cleanup failed\n");
            break;
        default:
            terminal_write("removedirectory: filesystem read, write or verification failed\n");
            break;
    }
}


static void shell_rename(const char *argument) {
    if (!argument) {
        shell_help("rn");
        return;
    }

    while (*argument == ' ' || *argument == '\t')
        ++argument;

    bool quoted = *argument == '"';
    if (quoted)
        ++argument;

    char source_name[125];
    u32 source_length = 0;

    while (*argument && (quoted ? *argument != '"' :
           (*argument != ' ' && *argument != '\t'))) {
        if (source_length >= sizeof(source_name) - 1) {
            terminal_write("rename: source path is too long\n");
            return;
        }
        source_name[source_length++] = *argument++;
    }

    if (quoted) {
        if (*argument != '"') {
            terminal_write("rename: missing closing quotation mark\n");
            return;
        }
        ++argument;
    }

    if (source_length == 0) {
        shell_help("rn");
        return;
    }

    source_name[source_length] = '\0';

    while (*argument == ' ' || *argument == '\t')
        ++argument;

    char new_name[13];
    u32 new_length = 0;

    while (*argument && *argument != ' ' && *argument != '\t') {
        if (new_length >= sizeof(new_name) - 1) {
            terminal_write("rename: new name must use the FAT 8.3 format\n");
            return;
        }
        new_name[new_length++] = *argument++;
    }

    if (new_length == 0) {
        shell_help("rn");
        return;
    }

    new_name[new_length] = '\0';

    while (*argument == ' ' || *argument == '\t')
        ++argument;

    if (*argument) {
        shell_help("rn");
        return;
    }

    char path[128];
    if (!shell_resolve_path(source_name, path, sizeof(path))) {
        terminal_write("rename: invalid or overly long source path\\n");
        return;
    }

    int result = frename(path, new_name);

    switch (result) {
        case FRENAME_OK:
            terminal_write("rename: PASS - renamed ");
            terminal_write(source_name);
            terminal_write(" to ");
            terminal_write(new_name);
            terminal_write("\n");
            break;
        case FRENAME_NOT_FOUND:
            terminal_write("rename: source not found\n");
            break;
        case FRENAME_INVALID:
            terminal_write("rename: invalid path or FAT 8.3 destination name\n");
            break;
        case FRENAME_READ_ONLY:
            terminal_write("rename: source is marked read-only\n");
            break;
        case FRENAME_EXISTS:
            terminal_write("rename: destination already exists\n");
            break;
        case FRENAME_BUSY:
            terminal_write("rename: close the source before renaming it\n");
            break;
        default:
            terminal_write("rename: filesystem read, write or verification failed\n");
            break;
    }
}

static void shell_cp(const char *argument) {
    if (!argument) {
        shell_help("cp");
        return;
    }

    char source_name[125];
    char destination_name[13];
    char source_path[128];
    char destination_path[16];
    char fat_name[11];

    while (*argument == ' ' || *argument == '\t')
        ++argument;

    u32 source_length = 0;
    while (argument[source_length] &&
           argument[source_length] != ' ' &&
           argument[source_length] != '\t') {
        if (source_length >= sizeof(source_name) - 1) {
            terminal_write("copy: source path is too long\n");
            return;
        }
        source_name[source_length] = argument[source_length];
        ++source_length;
    }

    if (source_length == 0) {
        shell_help("cp");
        return;
    }
    source_name[source_length] = '\0';
    argument += source_length;

    while (*argument == ' ' || *argument == '\t')
        ++argument;

    u32 destination_length = 0;
    while (argument[destination_length] &&
           argument[destination_length] != ' ' &&
           argument[destination_length] != '\t') {
        if (destination_length >= sizeof(destination_name) - 1) {
            terminal_write("copy: destination must be an 8.3 filename in the root directory\n");
            return;
        }
        destination_name[destination_length] = argument[destination_length];
        ++destination_length;
    }

    if (destination_length == 0) {
        shell_help("cp");
        return;
    }
    destination_name[destination_length] = '\0';
    argument += destination_length;

    while (*argument == ' ' || *argument == '\t')
        ++argument;

    if (*argument) {
        shell_help("cp");
        return;
    }

    if (!shell_make_fat83(destination_name, fat_name) ||
        strchr_local(destination_name, '/') != 0 ||
        strchr_local(destination_name, '\\') != 0) {
        terminal_write("copy: destination must be an 8.3 filename in the root directory\n");
        return;
    }

    if (!shell_resolve_path(source_name, source_path, sizeof(source_path)) ||
        !shell_resolve_path(destination_name, destination_path, sizeof(destination_path))) {
        terminal_write("copy: invalid or overly long path\\n");
        return;
    }

    DIR *source_dir = opendir(source_path);
    if (source_dir) {
        closedir(source_dir);
        terminal_write("copy: recursive directory copying is not supported yet\n");
        return;
    }

    FILE *source_fp = fopen(source_path, FOPEN_READ);
    if (!source_fp) {
        terminal_write("copy: source file not found\n");
        return;
    }

    unsigned long long source_size = fsize(source_fp);
    if (source_size > 0xFFFFFFFFULL) {
        fclose(source_fp);
        terminal_write("copy: source file is too large\n");
        return;
    }

    u32 length = (u32)source_size;
    u8 *buffer = malloc(length ? (size_t)length : 1);

    if (!buffer) {
        fclose(source_fp);
        terminal_write("copy: not enough memory\n");
        return;
    }

    u32 loaded = 0;
    while (loaded < length) {
        size_t count = fread(buffer + loaded, length - loaded, source_fp);
        if (count == 0)
            break;
        loaded += (u32)count;
    }

    int source_close = fclose(source_fp);

    if (loaded != length || source_close != 0) {
        free(buffer);
        terminal_write("copy: could not read and close the entire source file\n");
        return;
    }

    DIR *destination_dir = opendir(destination_path);
    if (destination_dir) {
        closedir(destination_dir);
        free(buffer);
        terminal_write("copy: destination is a directory, not a filename\n");
        return;
    }

    FILE *destination_fp = fopen(
        destination_path,
        FOPEN_WRITE | FOPEN_CREATE | FOPEN_TRUNCATE
    );

    if (!destination_fp) {
        free(buffer);
        terminal_write("copy: could not open destination for writing\n");
        return;
    }

    size_t written = length ? fwrite(buffer, length, destination_fp) : 0;

    if (written != length) {
        fabort(destination_fp);
        free(buffer);
        terminal_write("copy: write failed; the buffered changes were discarded\n");
        return;
    }

    if (fclose(destination_fp) != 0) {
        free(buffer);
        terminal_write("copy: destination commit failed\n");
        return;
    }

    FILE *verify = fopen(destination_path, FOPEN_READ);
    if (!verify) {
        free(buffer);
        terminal_write("copy: destination could not be reopened for verification\n");
        return;
    }

    bool verified = fsize(verify) == length;
    u32 verified_bytes = 0;
    u8 verify_buffer[256];

    while (verified && verified_bytes < length) {
        size_t chunk = (size_t)(length - verified_bytes);
        if (chunk > sizeof(verify_buffer))
            chunk = sizeof(verify_buffer);

        size_t count = fread(verify_buffer, chunk, verify);

        if (count != chunk ||
            memcmp(verify_buffer, buffer + verified_bytes, chunk) != 0) {
            verified = false;
            break;
        }

        verified_bytes += (u32)count;
    }

    int verify_close = fclose(verify);
    free(buffer);

    if (!verified || verified_bytes != length || verify_close != 0) {
        terminal_write("copy: FAIL - destination verification failed\n");
        return;
    }

    terminal_write("copy: PASS - copied ");
    terminal_write(source_name);
    terminal_write(" to ");
    terminal_write(destination_name);
    terminal_write("\n");
}
#define ED_MAX_FILE_SIZE 16384U
#define ED_MAX_LINES 8192U

typedef struct {
    const char *text;
    u32 length;
} ed_line_t;

static ed_line_t ed_lines[ED_MAX_LINES + 1];

static void shell_ed(const char *argument) {
    if (!argument) {
        terminal_write("edit: missing arguments\n");
        return;
    }

    while (*argument == ' ' || *argument == '\t')
        ++argument;

    char filename[13];
    u32 filename_length = 0;

    while (*argument &&
           *argument != ' ' &&
           *argument != '\t') {

        if (filename_length >= sizeof(filename) - 1) {
            terminal_write("edit: invalid filename\n");
            return;
        }

        filename[filename_length++] = *argument++;
    }

    if (filename_length == 0) {
        shell_help("ed");
        return;
    }

    filename[filename_length] = '\0';

    char fat_name[11];

    if (!shell_make_fat83(filename, fat_name) ||
        strchr_local(filename, '\\') != 0) {
        terminal_write("edit: invalid 8.3 filename\n");
        return;
    }

    while (*argument == ' ' || *argument == '\t')
        ++argument;

    if (!*argument) {
        terminal_write("edit: missing action\n");
        return;
    }

    const char *token_start = argument;

    while (*argument &&
           *argument != ' ' &&
           *argument != '\t')
        ++argument;

    const char *token_end = argument;
    char action = token_start[0];

    if (action != '+' && action != '=' && action != '-') {
        terminal_write("edit: action must be +, = or -\n");
        return;
    }

    u32 line_number = 0;
    bool has_line_number = false;
    const char *number_start = token_start + 1;
    const char *number_end = token_end;

    if (number_start == token_end) {
        const char *next = token_end;
        while (*next == ' ' || *next == '\t')
            ++next;

        if (*next >= '0' && *next <= '9') {
            number_start = next;
            number_end = next;

            while (*number_end &&
                   *number_end != ' ' &&
                   *number_end != '\t')
                ++number_end;
        }
    }

    for (const char *p = number_start;
         p < number_end;
         ++p) {
        if (*p < '0' || *p > '9') {
            terminal_write("edit: invalid line number\n");
            return;
        }

        u32 digit = (u32)(*p - '0');

        if (line_number > (0xFFFFFFFFU - digit) / 10U) {
            terminal_write("edit: line number is too large\n");
            return;
        }

        line_number = line_number * 10U + digit;
        has_line_number = true;
    }

    if (action != '+' && !has_line_number) {
        terminal_write("edit: this action requires a line number\n");
        return;
    }

    argument = number_end;

    /* Skip spaces after the action/line number. */
    while (*argument == ' ' || *argument == '\t')
        ++argument;

    const char *payload = 0;
    u32 payload_length = 0;

    if (action == '-') {
        if (*argument) {
            terminal_write(
                "edit: delete takes no text; example: ed notes.txt -1\n"
            );
            return;
        }
    } else {
        if (*argument == '"') {
            /* Quoted text: preserve spaces inside the quotes. */
            payload = ++argument;

            while (*argument && *argument != '"')
                ++argument;

            if (*argument != '"') {
                terminal_write(
                    "edit: missing closing quote; use \"text\" or plain text\n"
                );
                return;
            }

            payload_length = (u32)(argument - payload);
            ++argument;

            while (*argument == ' ' || *argument == '\t')
                ++argument;

            if (*argument) {
                terminal_write(
                    "edit: unexpected text after closing quote\n"
                );
                return;
            }
        } else {
            /*
             * Plain text: quotes are optional.
             * Keep internal spaces and trim trailing spaces/tabs.
             */
            payload = argument;
            const char *payload_end = argument;

            while (*payload_end)
                ++payload_end;

            while (payload_end > payload &&
                   (payload_end[-1] == ' ' ||
                    payload_end[-1] == '\t'))
                --payload_end;

            payload_length = (u32)(payload_end - payload);

            if (payload_length == 0) {
                terminal_write(
                    "edit: missing text; use \"\" for an empty line\n"
                );
                return;
            }
        }
    }

    char path[128];
    if (!shell_resolve_path(filename, path, sizeof(path))) {
        terminal_write("edit: invalid or overly long path\\n");
        return;
    }

    FILE *fp = fopen(path, 0);

    if (!fp) {
        terminal_write(
            "edit: file not found; create it with nw first\n"
        );
        return;
    }

    if (fp->size > ED_MAX_FILE_SIZE) {
        fclose(fp);
        terminal_write("edit: file exceeds the 16 KiB editor limit\n");
        return;
    }

    u32 old_size = (u32)fp->size;
    u8 *old_data = malloc((size_t)old_size + 1);
    u8 *new_data = malloc(ED_MAX_FILE_SIZE + 1);

    const char *message = 0;
    bool saved = false;

    if (!old_data || !new_data) {
        message = "edit: not enough memory\n";
        goto cleanup;
    }

    u32 loaded = 0;

    while (loaded < old_size) {
        size_t count = fread(
            old_data + loaded,
            old_size - loaded,
            fp
        );

        if (count == 0)
            break;

        loaded += (u32)count;
    }

    fclose(fp);
    fp = 0;

    if (loaded != old_size) {
        message = "edit: unable to read the whole file\n";
        goto cleanup;
    }

    old_data[old_size] = '\0';

    bool had_final_newline =
        old_size > 0 && old_data[old_size - 1] == '\n';

    u32 line_count = 0;
    u32 start = 0;

    for (u32 i = 0; i < old_size; ++i) {
        if (old_data[i] != '\n')
            continue;

        if (line_count >= ED_MAX_LINES) {
            message = "edit: file contains too many lines\n";
            goto cleanup;
        }

        ed_lines[line_count].text =
            (const char *)old_data + start;

        ed_lines[line_count].length = i - start;

        ++line_count;
        start = i + 1;
    }

    if (start < old_size) {
        if (line_count >= ED_MAX_LINES) {
            message = "edit: file contains too many lines\n";
            goto cleanup;
        }

        ed_lines[line_count].text =
            (const char *)old_data + start;

        ed_lines[line_count].length = old_size - start;

        ++line_count;
    }

    if (action == '+') {
        if (line_count >= ED_MAX_LINES) {
            message = "edit: maximum line count reached\n";
            goto cleanup;
        }

        u32 index;

        if (!has_line_number) {
            index = line_count;
        } else if (line_number == 0) {
            index = 0;
        } else {
            index = line_number - 1;
        }

        if (index > line_count)
            index = line_count;

        for (u32 i = line_count; i > index; --i)
            ed_lines[i] = ed_lines[i - 1];

        ed_lines[index].text = payload;
        ed_lines[index].length = payload_length;

        ++line_count;
    }

    else if (action == '=') {
        if (line_count == 0 && line_number == 1) {
            ed_lines[0].text = payload;
            ed_lines[0].length = payload_length;
            line_count = 1;
            had_final_newline = false;
        } else {
            if (line_number == 0 || line_number > line_count) {
                message =
                    "edit: line does not exist; use + to append\n";
                goto cleanup;
            }

            ed_lines[line_number - 1].text = payload;
            ed_lines[line_number - 1].length = payload_length;
        }
    }

    else {
        if (line_number == 0 || line_number > line_count) {
            message =
                "edit: line does not exist; file unchanged\n";
            goto cleanup;
        }

        u32 index = line_number - 1;

        for (u32 i = index; i + 1 < line_count; ++i)
            ed_lines[i] = ed_lines[i + 1];

        --line_count;

        if (line_count == 0)
            had_final_newline = false;
    }

    bool output_final_newline =
        line_count > 0 &&
        (had_final_newline ||
         ed_lines[line_count - 1].length == 0);

    u32 new_size = 0;

    for (u32 i = 0; i < line_count; ++i) {
        if (i != 0) {
            if (new_size >= ED_MAX_FILE_SIZE) {
                message = "edit: edited file exceeds 16 KiB\n";
                goto cleanup;
            }

            ++new_size;
        }

        if (ed_lines[i].length >
            ED_MAX_FILE_SIZE - new_size) {

            message = "edit: edited file exceeds 16 KiB\n";
            goto cleanup;
        }

        new_size += ed_lines[i].length;
    }

    if (output_final_newline) {
        if (new_size >= ED_MAX_FILE_SIZE) {
            message = "edit: edited file exceeds 16 KiB\n";
            goto cleanup;
        }

        ++new_size;
    }

    u32 output_offset = 0;

    for (u32 i = 0; i < line_count; ++i) {
        if (i != 0)
            new_data[output_offset++] = '\n';

        if (ed_lines[i].length != 0) {
            memcpy(
                new_data + output_offset,
                ed_lines[i].text,
                ed_lines[i].length
            );

            output_offset += ed_lines[i].length;
        }
    }

    if (output_final_newline)
        new_data[output_offset++] = '\n';

    {
        FILE *output = fopen(path, FOPEN_WRITE | FOPEN_TRUNCATE);

        if (!output) {
            message = "edit: unable to open file for native writing\n";
        } else {
            size_t written = output_offset
                ? fwrite(new_data, output_offset, output)
                : 0;

            if (written != output_offset) {
                fabort(output);
                message = "edit: write failed; original file was preserved\n";
            } else if (fclose(output) != 0) {
                message = "edit: disk write or commit failed\n";
            } else {
                FILE *verify = fopen(path, FOPEN_READ);

                if (!verify) {
                    message = "edit: saved file could not be reopened\n";
                } else {
                    bool matches = fsize(verify) == output_offset;
                    u32 checked = 0;
                    u8 verify_buffer[256];

                    while (matches && checked < output_offset) {
                        size_t chunk = (size_t)(output_offset - checked);

                        if (chunk > sizeof(verify_buffer))
                            chunk = sizeof(verify_buffer);

                        size_t count = fread(verify_buffer, chunk, verify);

                        if (count != chunk ||
                            memcmp(verify_buffer, new_data + checked, chunk) != 0) {
                            matches = false;
                            break;
                        }

                        checked += (u32)count;
                    }

                    int verify_close = fclose(verify);

                    if (matches && checked == output_offset && verify_close == 0) {
                        saved = true;
                    } else {
                        message = "edit: saved file verification failed\n";
                    }
                }
            }
        }
    }

cleanup:
    if (fp)
        fclose(fp);

    if (old_data)
        free(old_data);

    if (new_data)
        free(new_data);

    if (message)
        terminal_write(message);

    if (saved) {
        terminal_write("edit: PASS - saved ");
        terminal_write(filename);
        terminal_write("\n");
    }
}

static void shell_wt_status(void) {
    terminal_write("=== AngOS Watchtower Status ===\n");
    terminal_write("Diagnostics: ");
    terminal_write(diagnostics_is_initialized() ? "INITIALIZED\n" : "NOT INITIALIZED\n");
    terminal_write("Buffered events: ");
    print_u64_decimal(diagnostics_event_count());
    terminal_write(" / ");
    print_u64_decimal(diagnostics_event_capacity());
    terminal_write("\n");
}

static void shell_wt_log(u32 requested) {
    u32 count = diagnostics_event_count();
    u32 limit = requested;
    if (limit > diagnostics_event_capacity())
        limit = diagnostics_event_capacity();
    if (limit > count)
        limit = count;
    terminal_write("=== AngOS Watchtower Event History ===\n");
    if (count == 0) {
        terminal_write("No diagnostic events recorded.\n");
        return;
    }
    for (u32 i = count - limit; i < count; ++i) {
        char event[96];
        if (diagnostics_get_event(i, event, sizeof(event))) {
            terminal_write("[");
            print_u64_decimal((u64)i + 1);
            terminal_write("] ");
            terminal_write(event);
            terminal_write("\n");
        }
    }
}

static void shell_wt_release_blocks(void **blocks, u32 count) {
    while (count > 0) {
        --count;
        if (blocks[count]) {
            free(blocks[count]);
            blocks[count] = 0;
        }
    }
}

static bool shell_wt_memory_test(void) {
    const u32 sizes[] = {13, 507, 4096, 4103, 8192};
    const u32 block_count = sizeof(sizes) / sizeof(sizes[0]);
    u64 stable_free_pages = 0;

    for (u32 round = 0; round < 17; ++round) {
        void *blocks[5] = {0, 0, 0, 0, 0};
        bool passed = true;

        for (u32 i = 0; i < block_count; ++i) {
            blocks[i] = malloc(sizes[i]);
            if (!blocks[i]) {
                passed = false;
                break;
            }
        }

        if (passed) {
            for (u32 i = 0; i < block_count && passed; ++i) {
                for (u32 offset = 0; offset < sizes[i]; offset += PAGE_SIZE) {
                    if (!find_physaddr((u8 *)blocks[i] + offset)) {
                        passed = false;
                        break;
                    }
                }
                if (!find_physaddr((u8 *)blocks[i] + sizes[i] - 1))
                    passed = false;
            }
        }

        if (passed) {
            for (u32 i = 0; i < block_count; ++i) {
                u8 *bytes = (u8 *)blocks[i];
                for (u32 offset = 0; offset < sizes[i]; ++offset)
                    bytes[offset] = (u8)(0xA5u ^ round ^ i ^ (offset & 0xFFu));
            }

            for (u32 i = 0; i < block_count && passed; ++i) {
                u8 *bytes = (u8 *)blocks[i];
                for (u32 offset = 0; offset < sizes[i]; ++offset) {
                    u8 expected = (u8)(0xA5u ^ round ^ i ^ (offset & 0xFFu));
                    if (bytes[offset] != expected) {
                        passed = false;
                        break;
                    }
                }
            }
        }

        shell_wt_release_blocks(blocks, block_count);

        if (!passed) {
            diagnostics_log("Watchtower memory test: allocation, mapping or data verification failed.");
            terminal_write("Memory allocation and paging test: FAIL\n");
            return false;
        }

        u64 free_pages = phys_memory_free_pages();
        if (round == 0) {
            stable_free_pages = free_pages;
        } else if (free_pages != stable_free_pages) {
            diagnostics_log("Watchtower memory test: free-page count changed after a repeated allocation cycle.");
            terminal_write("Memory allocation and paging test: FAIL\n");
            terminal_write("Free-page count was not stable across repeated cycles.\n");
            return false;
        }
    }

    for (u32 round = 0; round < 32; ++round) {
        u64 before = phys_memory_free_pages();
        void *page = phys_page_alloc();
        if (!page || (((u64)page & (PAGE_SIZE - 1)) != 0)) {
            if (page)
                phys_page_free(page);
            diagnostics_log("Watchtower memory test: physical page allocation failed or returned an unaligned page.");
            terminal_write("Physical page allocation test: FAIL\n");
            return false;
        }
        if (phys_memory_free_pages() + 1 != before) {
            phys_page_free(page);
            diagnostics_log("Watchtower memory test: free-page counter did not decrease after allocation.");
            terminal_write("Physical page accounting test: FAIL\n");
            return false;
        }
        phys_page_free(page);
        if (phys_memory_free_pages() != before) {
            diagnostics_log("Watchtower memory test: physical page was not returned to the allocator.");
            terminal_write("Physical page release test: FAIL\n");
            return false;
        }
    }

    diagnostics_log("Watchtower memory test: allocation, mapping, data verification and physical page reuse passed.");
    terminal_write("Memory allocation test: PASS\n");
    terminal_write("Virtual mapping test: PASS\n");
    terminal_write("Physical page reuse test: PASS\n");
    terminal_write("Repeated cycles: 17 heap cycles, 32 physical page cycles\n");
    return true;
}

static bool shell_wt_filesystem_test(void) {
    u64 blocks = 0;
    u8 sector[512];

    if (!disk_probe(0, &blocks)) {
        diagnostics_log("Watchtower filesystem test: primary disk probe failed.");
        terminal_write("Disk probe: FAIL\n");
        return false;
    }

    if (!disk_read_sector(0, sector, 0)) {
        diagnostics_log("Watchtower filesystem test: sector-zero read failed.");
        terminal_write("Sector read: FAIL\n");
        return false;
    }

    int type = fat_detect(0);
    if (type != 12 && type != 16 && type != 32) {
        diagnostics_log("Watchtower filesystem test: no supported FAT filesystem was detected.");
        terminal_write("Filesystem detection: FAIL\n");
        return false;
    }
    if (type != 16) {
        diagnostics_log("Watchtower filesystem test: root-directory traversal currently requires FAT16 support.");
        terminal_write("Filesystem detected, but root-directory testing currently requires FAT16.\n");
        return false;
    }

    DIR *dir = opendir("|A/");
    if (!dir) {
        diagnostics_log("Watchtower filesystem test: root directory could not be opened.");
        terminal_write("Root directory open: FAIL\n");
        return false;
    }

    u32 entries = 0;
    dirent *entry;
    while ((entry = readdir(dir)) != 0) {
        ++entries;
        if (entries >= 4096) {
            closedir(dir);
            diagnostics_log("Watchtower filesystem test: root directory scan exceeded the safety limit.");
            terminal_write("Root directory scan: FAIL\n");
            return false;
        }
    }
    if (dir->reserved == DIR_STATE_ERROR) {
        closedir(dir);
        diagnostics_log("Watchtower filesystem test: directory traversal stopped after a disk read failure.");
        terminal_write("Root directory read: FAIL\n");
        return false;
    }
    closedir(dir);

    terminal_write("Disk probe: PASS\n");
    terminal_write("Sector-zero read: PASS\n");
    terminal_write("Filesystem: FAT");
    if (type == 12)
        terminal_write("12\n");
    else if (type == 16)
        terminal_write("16\n");
    else
        terminal_write("32\n");
    terminal_write("Root directory read: PASS\n");
    terminal_write("Root entries read: ");
    print_u64_decimal(entries);
    terminal_write("\nDisk sectors reported: ");
    print_u64_decimal(blocks);
    terminal_write("\n");
    diagnostics_log("Watchtower filesystem test: disk probe, sector read, FAT detection and root-directory traversal passed.");
    return true;
}

static bool shell_wt_verify_written_file(char *path, const char *expected, u32 expected_size) {
    FILE *fp = fopen(path, FOPEN_READ);
    if (!fp)
        return false;

    u8 buffer[2048];
    bool valid = expected_size <= sizeof(buffer) && fp->size == expected_size;
    size_t count = valid ? fread(buffer, expected_size, fp) : 0;

    if (valid)
        valid = count == expected_size && memcmp(buffer, expected, expected_size) == 0;

    int close_result = fclose(fp);
    return valid && close_result == 0;
}

static bool shell_wt_fatwrite_test(void) {
    if (!disktable || !volumes || volumes[1].disk >= 4 || volumes[1].partition >= 4 ||
        disktable[volumes[1].disk].parts[volumes[1].partition].fs != fat16) {
        terminal_write("FAT write test: volume B is not a mounted FAT16 volume\n");
        return false;
    }

    char path[] = "|B/WTWRITE.TXT";
    char initial[1300];
    char combined[1600];
    static const char appended[] = " + appended contents.";
    static const char replacement[] = "AngOS native FAT replacement contents verified.";

    for (u32 i = 0; i < sizeof(initial); ++i)
        initial[i] = (char)('A' + (i % 26));

    FILE *fp = fopen(path, FOPEN_WRITE | FOPEN_CREATE | FOPEN_TRUNCATE);
    if (!fp) {
        terminal_write("FAT write test: file creation failed\n");
        return false;
    }

    size_t written = fwrite(initial, sizeof(initial), fp);
    int close_result = fclose(fp);

    if (written != sizeof(initial) || close_result != 0 ||
        !shell_wt_verify_written_file(path, initial, sizeof(initial))) {
        terminal_write("FAT write test: multi-cluster creation or read-back failed\n");
        return false;
    }

    terminal_write("FAT write test: create, allocate and read-back PASS\n");

    memcpy(combined, initial, sizeof(initial));
    memcpy(combined + sizeof(initial), appended, sizeof(appended) - 1);

    fp = fopen(path, FOPEN_WRITE | FOPEN_APPEND);
    if (!fp) {
        terminal_write("FAT write test: append open failed\n");
        return false;
    }

    written = fwrite(appended, sizeof(appended) - 1, fp);
    close_result = fclose(fp);

    if (written != sizeof(appended) - 1 || close_result != 0 ||
        !shell_wt_verify_written_file(path, combined, sizeof(initial) + sizeof(appended) - 1)) {
        terminal_write("FAT write test: append or verification failed\n");
        return false;
    }

    terminal_write("FAT write test: append and read-back PASS\n");

    fp = fopen(path, FOPEN_WRITE | FOPEN_TRUNCATE);
    if (!fp) {
        terminal_write("FAT write test: replacement open failed\n");
        return false;
    }

    written = fwrite(replacement, sizeof(replacement) - 1, fp);
    close_result = fclose(fp);

    if (written != sizeof(replacement) - 1 || close_result != 0 ||
        !shell_wt_verify_written_file(path, replacement, sizeof(replacement) - 1)) {
        terminal_write("FAT write test: replacement or verification failed\n");
        return false;
    }

    terminal_write("FAT write test: replacement and read-back PASS\n");
    diagnostics_log("Native FAT write test passed: multi-cluster creation, append, replacement and read-back on volume B.");
    return true;
}

typedef struct {
    const char *full;
    const char *alias;
} shell_alias_pair_t;

static const shell_alias_pair_t shell_alias_pairs[] = {
    {"help", "h"},
    {"run", "r"},
    {"install", "i"},
    {"clear", "cls"},
    {"version", "ver"},
    {"list", "ls"},
    {"view", "v"},
    {"status", "stat"},
    {"new", "nw"},
    {"echo", "ec"},
    {"edit", "ed"},
    {"copy", "cp"},
    {"remove", "rm"},
    {"watchtower", "wt"}
};

static const char *shell_expand_first_word(const char *input, char *output, size_t capacity, bool watchtower_subcommand) {
    if (!input)
        input = "";
    while (*input == ' ' || *input == '\t')
        ++input;
    const char *end = input;
    while (*end && *end != ' ' && *end != '\t')
        ++end;
    size_t word_length = (size_t)(end - input);
    if (word_length == 0 || word_length >= 32 || capacity == 0)
        return input;
    char word[32];
    memcpy(word, input, word_length);
    word[word_length] = '\0';
    const char *replacement = 0;
    if (watchtower_subcommand) {
        if (strcmp_local(word, "lg") == 0)
            replacement = "log";
        else if (strcmp_local(word, "cls") == 0)
            replacement = "clear";
        else if (strcmp_local(word, "rp") == 0)
            replacement = "report";
    } else {
        for (u32 i = 0; i < sizeof(shell_alias_pairs) / sizeof(shell_alias_pairs[0]); ++i) {
            if (strcmp_local(word, shell_alias_pairs[i].full) == 0) {
                replacement = shell_alias_pairs[i].alias;
                break;
            }
        }
    }
    if (!replacement)
        return input;
    size_t replacement_length = 0;
    while (replacement[replacement_length])
        ++replacement_length;
    size_t suffix_length = 0;
    while (end[suffix_length])
        ++suffix_length;
    if (replacement_length + suffix_length >= capacity)
        return input;
    memcpy(output, replacement, replacement_length);
    memcpy(output + replacement_length, end, suffix_length + 1);
    return output;
}

static void shell_wt(const char *argument) {
    char command[64];
    u32 length = 0;
    if (!argument)
        argument = "";
    while (argument[length] && length < sizeof(command) - 1) {
        command[length] = argument[length];
        ++length;
    }
    if (argument[length]) {
        terminal_write("watchtower: subcommand is too long. Type 'h wt' for usage.\n");
        return;
    }
    command[length] = '\0';
    u32 start = 0;
    while (command[start] == ' ' || command[start] == '\t')
        ++start;
    while (length > start && (command[length - 1] == ' ' || command[length - 1] == '\t'))
        command[--length] = '\0';
    const char *sub = command + start;
    if (!*sub || strcmp_local(sub, "status") == 0) {
        shell_wt_status();
        return;
    }
    if (strcmp_local(sub, "log") == 0 || strcmp_local(sub, "lg") == 0) {
        shell_wt_log(10);
        return;
    }
    if (starts_with_local(sub, "log ") || starts_with_local(sub, "lg ")) {
        const char *p = starts_with_local(sub, "lg ") ? sub + 3 : sub + 4;
        while (*p == ' ' || *p == '\t')
            ++p;
        u32 limit = 0;
        bool valid = *p >= '0' && *p <= '9';
        while (*p >= '0' && *p <= '9') {
            u32 digit = (u32)(*p - '0');
            if (limit > (0xFFFFFFFFu - digit) / 10) {
                valid = false;
                break;
            }
            limit = limit * 10 + digit;
            ++p;
        }
        while (*p == ' ' || *p == '\t')
            ++p;
        if (!valid || *p || limit == 0) {
            terminal_write("Usage: watchtower log [count] | wt lg [count]\n");
            return;
        }
        shell_wt_log(limit);
        return;
    }
    if (strcmp_local(sub, "clear") == 0 || strcmp_local(sub, "cls") == 0) {
        diagnostics_clear_events();
        terminal_write("watchtower: in-memory event history cleared.\n");
        return;
    }
    if (strcmp_local(sub, "selftest") == 0) {
        terminal_write("watchtower: running the event-history self-test.\n");
        terminal_write(diagnostics_selftest() ? "watchtower self-test: PASS\n" : "watchtower self-test: FAIL\n");
        return;
    }
    if (strcmp_local(sub, "memtest") == 0) {
        terminal_write("watchtower: running repeated memory and paging tests.\n");
        shell_wt_memory_test();
        return;
    }
    if (strcmp_local(sub, "fscheck") == 0) {
        terminal_write("watchtower: running read-only disk and filesystem checks.\n");
        if (!shell_wt_filesystem_test())
            terminal_write("watchtower filesystem check: FAIL\n");
        else
            terminal_write("watchtower filesystem check: PASS\n");
        return;
    }
    if (strcmp_local(sub, "fatwrite") == 0) {
        terminal_write("watchtower: testing native FAT writes on volume B.\n");
        if (shell_wt_fatwrite_test())
            terminal_write("watchtower FAT write test: PASS\n");
        else
            terminal_write("watchtower FAT write test: FAIL\n");
        return;
    }
    if (strcmp_local(sub, "report") == 0 || strcmp_local(sub, "rp") == 0) {
        terminal_write("=== AngOS Watchtower Report ===\n");
        shell_wt_status();
        shell_wt_log(10);
        terminal_write("Fatal panic details are handled by the kernel panic reporter.\n");
        return;
    }
    terminal_write("watchtower: unknown subcommand. Type 'h wt' for usage.\n");
}

static const char *shell_normalize_command(const char *command) {
    static char normalized[256];
    char input[256];
    if (!command)
        command = "";
    u32 n = 0;
    while (command[n] && n < sizeof(input) - 1) {
        input[n] = command[n];
        ++n;
    }
    if (command[n])
        return command;
    input[n] = '\0';
    u32 end = 0;
    while (input[end] && input[end] != ' ' && input[end] != '\t') {
        if (input[end] >= 'A' && input[end] <= 'Z')
            input[end] += 'a' - 'A';
        ++end;
    }
    static const char *full_names[] = {"help", "clear", "version", "list", "view", "status", "new", "newdirectory", "echo", "edit", "copy", "remove", "removedirectory", "rename", "watchtower", "powerdown", "run", "install", "package", "runcheck"};
    static const char *aliases[] = {"h", "cls", "ver", "ls", "v", "stat", "nw", "nwd", "ec", "ed", "cp", "rm", "rmd", "rn", "wt", "pd", "r", "i", "pk", "rcheck"};
    for (u32 k = 0; k < sizeof(full_names) / sizeof(full_names[0]); ++k) {
        u32 length = 0;
        while (full_names[k][length])
            ++length;
        if (length != end)
            continue;
        u32 j = 0;
        while (j < length && input[j] == full_names[k][j])
            ++j;
        if (j != length)
            continue;
        u32 out = 0;
        while (aliases[k][out]) {
            normalized[out] = aliases[k][out];
            ++out;
        }
        for (u32 i = end; input[i] && out < sizeof(normalized) - 1; ++i)
            normalized[out++] = input[i];
        normalized[out] = '\0';
        return normalized;
    }
    for (u32 i = 0; i <= n; ++i)
        normalized[i] = input[i];
    return normalized;
}

static void shell_task_number(u64 value) {
    u64 digits = value;
    u32 width = 1;
    while (digits >= 10) {
        digits /= 10;
        ++width;
    }
    print_u64_decimal(value);
    while (width++ < 7)
        terminal_write(" ");
}

static void shell_tasks(void) {
    terminal_write("PID    PPID   STATE    NAME\n");
    terminal_write("0      -      RUNNING  Shell\n");
    u32 count = 0;
    for (u32 index = 0; index < 64; ++index) {
        process_info info;
        if (!process_get_record(index, &info) || info.state != PROCESS_RUNNING)
            continue;
        task_info task;
        const char *state = "UNKNOWN  ";
        if (task_get_info(info.id, &task)) {
            if (task.state == TASK_READY)
                state = "READY    ";
            else if (task.state == TASK_RUNNING)
                state = "RUNNING  ";
            else if (task.state == TASK_BLOCKED)
                state = "BLOCKED  ";
        }
        shell_task_number(info.id);
        shell_task_number(info.parent_id);
        terminal_write(state);
        terminal_write(info.name[0] ? info.name : "User process");
        terminal_write("\n");
        ++count;
    }
    if (!count)
        terminal_write("No active user processes found.\n");
}

static void shell_stop(const char *argument) {
    u64 id = 0;
    if (!*argument) {
        shell_help("stop");
        return;
    }
    while (*argument >= '0' && *argument <= '9') {
        u64 digit = (u64)(*argument++ - '0');
        if (id > (~(u64)0 - digit) / 10) {
            terminal_write("stop: invalid process ID\n");
            return;
        }
        id = id * 10 + digit;
    }
    while (*argument == ' ' || *argument == '\t')
        ++argument;
    if (*argument) {
        terminal_write("stop: invalid process ID\n");
        return;
    }
    if (!id) {
        terminal_write("stop: cannot stop the shell\n");
        return;
    }
    process_info info;
    if (!process_get_info(id, &info) || info.state != PROCESS_RUNNING) {
        terminal_write("stop: no active process with that ID\n");
        return;
    }
    if (!process_terminate(id)) {
        terminal_write("stop: process is not owned by the shell or cannot be stopped\n");
        return;
    }
    terminal_write("stop: stopped process ");
    print_u64_decimal(id);
    terminal_write("\n");
}

static void shell_help(const char *topic) {
    char expanded_topic[64];
    topic = shell_expand_first_word(topic, expanded_topic, sizeof(expanded_topic), false);
    if (!topic)
        topic = "";
    while (*topic == ' ' || *topic == '\t')
        ++topic;

    topic = shell_normalize_command(topic);
    if (strcmp_local(topic, "delete") == 0 || strcmp_local(topic, "del") == 0) topic = "rm";
    const char *detail = topic;
    if (starts_with_local(detail, "wt ")) {
        detail += 3;
        if (strcmp_local(detail, "status") == 0)
            terminal_write("watchtower status: show diagnostic initialization and event count.\n");
        else if (strcmp_local(detail, "log") == 0 || strcmp_local(detail, "lg") == 0)
            terminal_write("watchtower log [count] (alias lg): show recent events; default 10, maximum 32.\n");
        else if (strcmp_local(detail, "clear") == 0 || strcmp_local(detail, "cls") == 0)
            terminal_write("watchtower clear (alias cls): clear in-memory event history.\n");
        else if (strcmp_local(detail, "selftest") == 0)
            terminal_write("watchtower selftest: verify event history.\n");
        else if (strcmp_local(detail, "memtest") == 0)
            terminal_write("watchtower memtest: test heap, paging and physical-page allocation.\n");
        else if (strcmp_local(detail, "fscheck") == 0)
            terminal_write("watchtower fscheck: run read-only filesystem checks.\n");
        else if (strcmp_local(detail, "fatwrite") == 0)
            terminal_write("watchtower fatwrite: test FAT writes on volume B.\n");
        else if (strcmp_local(detail, "report") == 0 || strcmp_local(detail, "rp") == 0)
            terminal_write("watchtower report (alias rp): show status and recent events.\n");
        else
            terminal_write("Unknown Watchtower subcommand. Use help watchtower.\n");
        return;
    }
    if (!*topic) {
        terminal_write("ANGOS COMMAND REFERENCE\n");
        terminal_write("Use: help [command] | h [command] for detailed help.\n");
        terminal_write("Notation: <required> must be supplied; [optional] may be omitted.\n");
        terminal_write("          Do not type the angle brackets or square brackets.\n\n");
        terminal_write("Native utilities: run FILES.ELF, run PKG.ELF, run INPUT.ELF\n");
        terminal_write("Use help files, help package or help input for native utility details.\n");
        terminal_write("COMMAND / ALIAS                 USAGE\n");
        terminal_write("------------------------------  ----------------------------------------\n");
        terminal_write("help / h                        help [command]\n");
        terminal_write("tasks                           tasks\n");
        terminal_write("stop                            stop <PID>\n");
        terminal_write("run / r                         run <executable> [arguments]\n");
        terminal_write("start                           start <executable> [arguments]\n");
        terminal_write("runcheck / rcheck               runcheck <executable> [arguments]\n");
        terminal_write("package / pk                    package <install|remove|list|info> [argument]\n");
        terminal_write("cd                              cd [directory]\n");
        terminal_write("install / i                     install <staged-file> [name]\n");
        terminal_write("clear / cls                     clear\n");
        terminal_write("version / ver                   version\n");
        terminal_write("disk                            disk\n");
        terminal_write("diskread                        diskread\n");
        terminal_write("diskinit                        diskinit\n");
        terminal_write("fstest                          fstest\n");
        terminal_write("list / ls                       list [directory]\n");
        terminal_write("view / v                        view <file>\n");
        terminal_write("status / stat                   status <path>\n");
        terminal_write("new / nw                        new <filename>\n");
        terminal_write("newdirectory / nwd              newdirectory <directory-path>\n");
        terminal_write("removedirectory / rmd           removedirectory <directory-path>\n");
        terminal_write("rename / rn                     rename <path> <new-name>\n");
        terminal_write("echo / ec                       echo [text]\n");
        terminal_write("edit / ed                       edit <file> <action> [text]\n");
        terminal_write("copy / cp                       copy <source> <destination>\n");
        terminal_write("delete / del                   delete <path>\n");
        terminal_write("watchtower / wt                 watchtower [subcommand]\n");
        terminal_write("  watchtower status | wt status\n");
        terminal_write("  watchtower log [count] | watchtower lg [count]\n");
        terminal_write("  wt log [count] | wt lg [count]\n");
        terminal_write("  watchtower clear | watchtower cls\n");
        terminal_write("  wt clear | wt cls\n");
        terminal_write("  watchtower selftest | wt selftest\n");
        terminal_write("  watchtower memtest | wt memtest\n");
        terminal_write("  watchtower fscheck | wt fscheck\n");
        terminal_write("  watchtower fatwrite | wt fatwrite\n");
        terminal_write("  watchtower report | watchtower rp\n");
        terminal_write("  wt report | wt rp\n");
        terminal_write("fat                             fat\n");
        terminal_write("fatls                           fatls\n");
        terminal_write("fatcat                          fatcat <filename>\n");
        terminal_write("powerdown / pd                  powerdown\n");
        return;
    }
    if (strcmp_local(topic, "r") == 0) {
        terminal_write("Command: run | r\nPurpose: Launch a native AngOS executable and display its exit code.\nUsage  : run <executable-or-path> [arguments]\nAlias  : r (same arguments)\nDetails: Relative executable paths start in the current directory.\nExample: run HELLO.ELF\n         r ARGS.ELF one two\n");
    } else if (strcmp_local(topic, "rcheck") == 0) {
        terminal_write("Command: runcheck | rcheck\n");
        terminal_write("Purpose: Repeatedly launch a native executable and check physical free-page stability after each exit.\n");
        terminal_write("Usage  : runcheck <executable-or-path> [arguments]\n");
        terminal_write("Alias  : rcheck (same arguments)\n");
        terminal_write("Details: Runs one warm-up launch followed by five measured launches.\n");
        terminal_write("         Reports PASS when the free-page count returns to the same baseline after every launch.\n");
        terminal_write("         This checks physical-page stability, not every resource or every possible leak.\n");
        terminal_write("Example: runcheck HELLO.ELF\n");
        terminal_write("         rcheck ARGS.ELF one two\n");
    } else if (strcmp_local(topic, "i") == 0) {
        terminal_write("Command: install | i\nPurpose: Validate and install a staged native executable.\nUsage  : install <staged-8.3-name> [installed-8.3-name]\nAlias  : i (same arguments)\nSource: /vol/A/APPS/; existing files are not replaced.\nExample: install HELLO.ELF\n         i HELLO.ELF TEST.ELF\n");
    } else if (strcmp_local(topic, "cd") == 0) {
        terminal_write("Command: cd\n");
        terminal_write("Purpose: Change the shell's current directory on volume A.\n");
        terminal_write("Usage  : cd [directory]\n");
        terminal_write("Details: Paths are relative to the current directory; / starts at the volume root.\n");
        terminal_write("         Use cd .. to move to the parent, cd . to stay, or cd with no path to return to root.\n");
        terminal_write("         list, view, status, new, remove and directory utilities use the current directory.\n");
        terminal_write("Example: cd APPS\n");
        terminal_write("         cd ..\n");
        terminal_write("         list\n");
    } else if (strcmp_local(topic, "files") == 0) {
        terminal_write("Native utility: files\nUsage  : run FILES.ELF list [path]\n       run FILES.ELF view <path>\n       run FILES.ELF copy <source> <destination>\n       run FILES.ELF remove|mkdir|rmdir <path>\n");
    } else if (strcmp_local(topic, "pk") == 0) {
        terminal_write("Command: package | pk\n");
        terminal_write("Purpose: Manage locally installed AngOS software packages.\n");
        terminal_write("Usage  : package install <manifest> | pk install <manifest>\n");
        terminal_write("         package list|ls | pk list|ls\n");
        terminal_write("         package info|show <name> | pk info|show <name>\n");
        terminal_write("         package remove|uninstall <name> | pk remove|uninstall <name>\n");
        terminal_write("Aliases: ls=list, uninstall|un=remove, show=info.\n");
        terminal_write("Details: First install PKG.ELF with install PKG.ELF. The package\n");
        terminal_write("         utility then manages local packages. Dependencies must\n");
        terminal_write("         already be installed.\n");
        terminal_write("Example: package install /vol/A/APPS/HELLO.PKG\n");
    } else if (strcmp_local(topic, "input") == 0) {
        terminal_write("Native utility: input\nUsage  : run INPUT.ELF\nReads a line from the foreground keyboard and echoes it.\n");
    } else if (strcmp_local(topic, "h") == 0) {
        terminal_write("Command: help | h\n");
        terminal_write("Purpose: Show the complete command reference or help for one command.\n");
        terminal_write("Usage  : help [command] | h [command]\n");
        terminal_write("Details: Omit command to display the full command list. Supply either\n");
        terminal_write("          the full command name or its listed alias for detailed help.\n");
        terminal_write("Example: help edit\n");
        terminal_write("          h ed\n");
    } else if (strcmp_local(topic, "tasks") == 0) {
        terminal_write("Command: tasks\nPurpose: List the shell and active user processes.\n");
        terminal_write("Usage  : tasks\nDetails: Shows process IDs, parent IDs, scheduler states and names.\n");
    } else if (strcmp_local(topic, "stop") == 0) {
        terminal_write("Command: stop\nPurpose: Stop an active user process owned by the shell.\n");
        terminal_write("Usage  : stop <PID>\nDetails: The shell cannot be stopped. Use tasks to find process IDs.\n");
    } else if (strcmp_local(topic, "start") == 0) {
        terminal_write("Command: start\nPurpose: Start an application without waiting for it to finish.\n");
        terminal_write("Usage  : start <executable> [arguments]\n");
        terminal_write("Details: Use tasks to view it and stop <PID> to stop it.\n");
        terminal_write("          Background applications cannot read shell input.\n");
    } else if (strcmp_local(topic, "cls") == 0) {
        terminal_write("Command: clear | cls\n");
        terminal_write("Purpose: Clear the current terminal display without restarting AngOS.\n");
        terminal_write("Usage  : clear | cls\n");
        terminal_write("Example: clear\n");
        terminal_write("          cls\n");
    } else if (strcmp_local(topic, "ver") == 0) {
        terminal_write("Command: version | ver\n");
        terminal_write("Purpose: Display the AngOS version and architecture string.\n");
        terminal_write("Usage  : version | ver\n");
        terminal_write("Example: version\n");
    } else if (strcmp_local(topic, "disk") == 0) {
        terminal_write("Command: disk\n");
        terminal_write("Purpose: Probe the primary ATA disk and display its reported capacity.\n");
        terminal_write("Usage  : disk\n");
        terminal_write("Details: This reports whether the primary disk responds to identification.\n");
        terminal_write("Example: disk\n");
    } else if (strcmp_local(topic, "diskread") == 0) {
        terminal_write("Command: diskread\n");
        terminal_write("Purpose: Read disk sector zero and display its signature information.\n");
        terminal_write("Usage  : diskread\n");
        terminal_write("Details: This is a read-only diagnostic command. It does not change the disk.\n");
        terminal_write("Example: diskread\n");
    } else if (strcmp_local(topic, "diskinit") == 0) {
        terminal_write("Command: diskinit\n");
        terminal_write("Purpose: Initialize the disk, partition and filesystem tables.\n");
        terminal_write("Usage  : diskinit\n");
        terminal_write("Details: Reports the filesystem type detected for the primary partition.\n");
        terminal_write("Example: diskinit\n");
    } else if (strcmp_local(topic, "fstest") == 0) {
        terminal_write("Command: fstest\n");
        terminal_write("Purpose: Test opening and reading a known bootloader file.\n");
        terminal_write("Usage  : fstest\n");
        terminal_write("Details: Use this to investigate basic file-open and file-read behaviour.\n");
        terminal_write("          It is a diagnostic test and does not repair the filesystem.\n");
        terminal_write("Example: fstest\n");
    } else if (strcmp_local(topic, "ls") == 0) {
        terminal_write("Command: list | ls\n");
        terminal_write("Purpose: Display the entries in a directory.\n");
        terminal_write("Usage  : list [directory] | ls [directory]\n");
        terminal_write("Details: If directory is omitted, the current directory is listed. Use / for the volume root.\n");
        terminal_write("Example: list\n");
        terminal_write("          ls EFI/BOOT\n");
    } else if (strcmp_local(topic, "v") == 0) {
        terminal_write("Command: view | v\n");
        terminal_write("Purpose: Display readable text from one file without editing it.\n");
        terminal_write("Usage  : view <file> | v <file>\n");
        terminal_write("Details: The file argument is required. Output is sent to the terminal.\n");
        terminal_write("Example: view notes.txt\n");
        terminal_write("          v notes.txt\n");
    } else if (strcmp_local(topic, "stat") == 0) {
        terminal_write("Command: status | stat\n");
        terminal_write("Purpose: Report whether a path is a file or directory, and show file size.\n");
        terminal_write("Usage  : status <path> | stat <path>\n");
        terminal_write("Details: The path is required. This command does not modify the target.\n");
        terminal_write("Example: status notes.txt\n");
        terminal_write("          stat notes.txt\n");
    } else if (strcmp_local(topic, "nw") == 0) {
        terminal_write("Command: new | nw\n");
        terminal_write("Purpose: Create a new empty file.\n");
        terminal_write("Usage  : new <filename> | nw <filename>\n");
        terminal_write("Details: The filename is required. The current implementation supports\n");
        terminal_write("          FAT 8.3 filenames in the current directory on native FAT volumes.\n");
        terminal_write("          Existing files are left unchanged.\n");
        terminal_write("Example: new notes.txt\n");
        terminal_write("          nw notes.txt\n");
    } else if (strcmp_local(topic, "nwd") == 0) {
        terminal_write("Command: newdirectory | nwd\n");
        terminal_write("Purpose: Create a directory through the native FAT filesystem.\n");
        terminal_write("Usage  : newdirectory <directory-path> | nwd <directory-path>\n");
        terminal_write("Details: Supports FAT12, FAT16 and FAT32 volumes and nested paths.\n");
        terminal_write("          Directory names currently use the FAT 8.3 format.\n");
        terminal_write("          The parent directory must already exist.\n");
        terminal_write("Example: newdirectory PROJECT\n");
    } else if (strcmp_local(topic, "rmd") == 0) {
        terminal_write("Command: removedirectory | rmd\n");
        terminal_write("Purpose: Remove an empty directory through the native FAT filesystem.\n");
        terminal_write("Usage  : removedirectory <directory-path> | rmd <directory-path>\n");
        terminal_write("Details: Non-empty directories and the filesystem root are protected.\n");
        terminal_write("          Close the directory before removing it.\n");
        terminal_write("Example: removedirectory PROJECT\n");
    } else if (strcmp_local(topic, "rn") == 0) {
        terminal_write("Command: rename | rn\n");
        terminal_write("Purpose: Rename a file or directory in its current parent directory.\n");
        terminal_write("Usage  : rename <path> <new-name> | rn <path> <new-name>\n");
        terminal_write("Details: The new name must use the FAT 8.3 format.\n");
        terminal_write("          The destination name must not already exist.\n");
        terminal_write("Example: rename NOTES.TXT NOTES.BAK\n");
    } else if (strcmp_local(topic, "ec") == 0) {
        terminal_write("Command: echo | ec\n");
        terminal_write("Purpose: Print text to the terminal.\n");
        terminal_write("Usage  : echo [text] | ec [text]\n");
        terminal_write("Details: Text is optional. With no text, the command prints a blank line.\n");
        terminal_write("          The text is displayed only; it is not saved to a file.\n");
        terminal_write("Example: echo Hello from AngOS\n");
        terminal_write("          ec Hello from AngOS\n");
    } else if (strcmp_local(topic, "ed") == 0) {
        terminal_write("Command: edit | ed\n");
        terminal_write("Purpose: Insert, replace or delete one line in an existing text file.\n");
        terminal_write("Usage  : edit <file> <action> [text] | ed <file> <action> [text]\n");
        terminal_write("Details: The file and action are required. Text is required for insert\n");
        terminal_write("          and replace actions, and must be omitted for delete actions.\n");
        terminal_write("          Line numbers start at 1. Do not type the placeholder brackets.\n\n");
        terminal_write("Actions:\n");
        terminal_write("  edit <file> +<line> <text>  Insert before the specified line\n");
        terminal_write("  edit <file> + <text>        Append a line at the end\n");
        terminal_write("  edit <file> +0 <text>       Insert at the beginning\n");
        terminal_write("  edit <file> =<line> <text>  Replace an existing line\n");
        terminal_write("  edit <file> -<line>         Delete an existing line\n\n");
        terminal_write("Details: The line placeholder is replaced with digits, such as 1 or 2.\n");
        terminal_write("          Plain text can contain spaces. Double quotes are optional unless\n");
        terminal_write("          needed to represent an empty line. The file must exist first.\n");
        terminal_write("          The editor has a 16 KiB file-size limit and does not support ranges.\n\n");
        terminal_write("Examples:\n");
        terminal_write("  edit notes.txt + First line\n");
        terminal_write("  ed notes.txt +2 A new second line\n");
        terminal_write("  edit notes.txt =1 Updated first line\n");
        terminal_write("  edit notes.txt -1\n");
        terminal_write("  ed notes.txt +1 \"Text with spaces\"\n");
    } else if (strcmp_local(topic, "cp") == 0) {
        terminal_write("Command: copy | cp\n");
        terminal_write("Purpose: Copy one file to a destination in the current directory.\n");
        terminal_write("Usage  : copy <source-file> <destination-name> | cp <source-file> <destination-name>\n");
        terminal_write("Details: Both arguments are required. The source can be in a subdirectory;\n");
        terminal_write("          the destination is a FAT 8.3 filename in the current directory.\n");
        terminal_write("          Directory copying is not supported.\n");
        terminal_write("Example: copy notes.txt backup.txt\n");
        terminal_write("          cp notes.txt backup.txt\n");
    } else if (strcmp_local(topic, "rm") == 0) {
        terminal_write("Command: delete | del (legacy: remove | rm)\n");
        terminal_write("Purpose: Delete a file through the native FAT filesystem.\n");
        terminal_write("Usage  : delete <path> | del <path>\n");
        terminal_write("Details: Supports FAT12, FAT16 and FAT32 files, including nested paths\n");
        terminal_write("          and long filenames. Put double quotes around names containing spaces.\n");
        terminal_write("          Directories cannot be removed with this command.\n");
        terminal_write("          Deletion is permanent. Check the path before deleting.\n");
        terminal_write("Examples: delete notes.txt\n");
        terminal_write("          del documents/notes.txt\n");
        terminal_write("          delete \"My Notes.txt\"\n");
        } else if (strcmp_local(topic, "wt") == 0) {
        terminal_write("Command: watchtower | wt\n");
        terminal_write("Purpose: Diagnose AngOS, inspect recent events and run health checks.\n");
        terminal_write("Usage  : watchtower [subcommand] | wt [subcommand]\n");
        terminal_write("Details: Watchtower records up to 32 diagnostic events in memory.\n");
        terminal_write("          The history is cleared whenever AngOS starts.\n\n");
        terminal_write("Notation: <required> must be supplied; [optional] may be omitted.\n");
        terminal_write("          Do not type the brackets themselves.\n\n");
        terminal_write("Subcommands:\n");
        terminal_write("  watchtower status | wt status\n");
        terminal_write("      Show diagnostic initialization and the number of buffered events.\n\n");
        terminal_write("  watchtower log [count] | wt log [count] | watchtower lg [count] | wt lg [count]\n");
        terminal_write("      Display recent events from oldest to newest. Count defaults to 10\n");
        terminal_write("      and is capped at the 32 events held in memory. Count must be positive.\n\n");
        terminal_write("  watchtower clear | wt clear | watchtower cls | wt cls\n");
        terminal_write("      Clear only the in-memory event history.\n\n");
        terminal_write("  watchtower selftest | wt selftest\n");
        terminal_write("      Record and verify a test event in the event history.\n\n");
        terminal_write("  watchtower memtest | wt memtest\n");
        terminal_write("      Exercise repeated heap allocations, data integrity, virtual mappings\n");
        terminal_write("      and physical-page allocation and release.\n\n");
        terminal_write("  watchtower fscheck | wt fscheck\n");
        terminal_write("      Run read-only disk, filesystem and root-directory checks.\n\n");
        terminal_write("  watchtower fatwrite | wt fatwrite\n");
        terminal_write("      Test multi-cluster creation, append and replacement on FAT16 volume B.\n\n");
        terminal_write("  watchtower report | wt report | watchtower rp | wt rp\n");
        terminal_write("      Show current diagnostic status and the 10 most recent events.\n\n");
        terminal_write("Examples:\n");
        terminal_write("  watchtower log 20\n");
        terminal_write("  wt lg 10\n");
        terminal_write("  watchtower cls\n");
        terminal_write("  wt rp\n");

    } else if (strcmp_local(topic, "fat") == 0) {
        terminal_write("Command: fat\n");
        terminal_write("Purpose: Detect the FAT filesystem type on the primary disk.\n");
        terminal_write("Usage  : fat\n");
        terminal_write("Details: This reports the detected type; it does not format the volume.\n");
        terminal_write("Example: fat\n");
    } else if (strcmp_local(topic, "fatls") == 0) {
        terminal_write("Command: fatls\n");
        terminal_write("Purpose: Run the legacy FAT16 root-directory listing routine.\n");
        terminal_write("Usage  : fatls\n");
        terminal_write("Details: Retained for compatibility and low-level filesystem diagnostics.\n");
        terminal_write("          Use list or ls for ordinary directory listings.\n");
        terminal_write("Example: fatls\n");
    } else if (strcmp_local(topic, "fatcat") == 0) {
        terminal_write("Command: fatcat\n");
        terminal_write("Purpose: Read a file using the legacy FAT16 reader.\n");
        terminal_write("Usage  : fatcat <filename>\n");
        terminal_write("Details: Retained for compatibility and diagnostics. Use view or v for\n");
        terminal_write("          ordinary file display.\n");
        terminal_write("Example: fatcat notes.txt\n");
    } else if (strcmp_local(topic, "pd") == 0) {
        terminal_write("Command: powerdown | pd\n");
        terminal_write("Purpose: Safely close open files, flush storage and power off.\n");
        terminal_write("Usage  : powerdown | pd\n");
        terminal_write("Details: Shutdown is cancelled if a file commit or drive flush fails.\n");
        terminal_write("Example: powerdown\n");
    } else {
        terminal_write("No detailed help is available for that command.\n");
        terminal_write("Usage  : help [command] or h [command]\n");
    }
}

static bool shell_app_path(const char *name, char path[VFS_PATH_MAX], bool staged) {
    if (!name || !*name)
        return false;
    if (!staged && *name == '/') {
        u32 i = 0;
        while (name[i] && i < VFS_PATH_MAX - 1) {
            path[i] = name[i];
            ++i;
        }
        path[i] = 0;
        return !name[i];
    }
    if (!staged) {
        char resolved[VFS_PATH_MAX];
        if (!shell_resolve_path(name, resolved, sizeof(resolved)))
            return false;
        const char *prefix = "/vol/A/";
        u32 n = 0;
        while (prefix[n]) {
            path[n] = prefix[n];
            ++n;
        }
        u32 i = 3;
        while (resolved[i] && n < VFS_PATH_MAX - 1)
            path[n++] = resolved[i++];
        path[n] = 0;
        return !resolved[i];
    }
    const char *prefix = "/vol/A/APPS/";
    u32 n = 0;
    while (prefix[n]) {
        path[n] = prefix[n];
        ++n;
    }
    u32 i = 0;
    while (name[i] && n < VFS_PATH_MAX - 1) {
        if (name[i] == '/' || name[i] == '\\' || name[i] == '|' || name[i] == ':')
            return false;
        path[n++] = name[i++];
    }
    path[n] = 0;
    return i && !name[i];
}

static void shell_run_app_checked(const char *argument, bool check_memory) {
    char input[128], path[VFS_PATH_MAX];
    const char *argv[16];
    u32 length = 0, argc = 0;
    while (argument[length] && length < sizeof(input) - 1) {
        input[length] = argument[length]; ++length;
    }
    if (argument[length]) { terminal_write("run: command too long\n"); return; }
    input[length] = 0;
    char *p = input;
    while (*p) {
        while (*p == ' ' || *p == '\t') ++p;
        if (!*p) break;
        if (argc == 16) { terminal_write("run: too many arguments\n"); return; }
        argv[argc++] = p;
        while (*p && *p != ' ' && *p != '\t') ++p;
        if (*p) *p++ = 0;
    }
    if (!argc || !shell_app_path(argv[0], path, false)) {
        shell_help("run"); return;
    }
    u64 baseline = 0;
    u32 rounds = check_memory ? 6U : 1U;
    for (u32 round = 0; round < rounds; ++round) {
        u64 id = process_create_vfs_args(path, argc, argv);
        if (!id) { terminal_write("run: executable not found or invalid\n"); return; }
        int status;
        syscall_console_set_input_owner(id);
        bool waited = process_wait(id, &status);
        syscall_console_set_input_owner(0);
        if (!waited) {
            terminal_write("run: process wait failed\n"); return;
        }
        terminal_write("run: exit code ");
        if (status < 0) { terminal_write("-"); print_u64_decimal((u64)(-(long long)status)); }
        else print_u64_decimal((u64)status);
        terminal_write("\n");
        if (check_memory) {
            u64 free_pages = phys_memory_free_pages();
            if (round == 0) {
                baseline = free_pages;
                terminal_write("runcheck: baseline free pages ");
                print_u64_decimal(baseline);
                terminal_write("\n");
            } else if (free_pages != baseline) {
                terminal_write("runcheck: free-page count changed: ");
                print_u64_decimal(free_pages);
                terminal_write("\n");
                return;
            }
        }
    }
    if (check_memory)
        terminal_write("runcheck: PASS (5 stable launches after warmup)\n");
}

static void shell_run_app(const char *argument) {
    shell_run_app_checked(argument, false);
}

static void shell_run_app_background(const char *argument) {
    char input[128], path[VFS_PATH_MAX];
    const char *argv[16];
    u32 length = 0, argc = 0;
    while (argument[length] && length < sizeof(input) - 1) {
        input[length] = argument[length];
        ++length;
    }
    if (argument[length]) {
        terminal_write("start: command too long\n");
        return;
    }
    input[length] = 0;
    char *p = input;
    while (*p) {
        while (*p == ' ' || *p == '\t')
            ++p;
        if (!*p)
            break;
        if (argc == 16) {
            terminal_write("start: too many arguments\n");
            return;
        }
        argv[argc++] = p;
        while (*p && *p != ' ' && *p != '\t')
            ++p;
        if (*p)
            *p++ = 0;
    }
    if (!argc || !shell_app_path(argv[0], path, false)) {
        shell_help("start");
        return;
    }
    u64 id = process_create_vfs_args(path, argc, argv);
    if (!id) {
        terminal_write("start: executable not found or invalid\n");
        return;
    }
    terminal_write("start: started process ");
    print_u64_decimal(id);
    terminal_write("\n");
}

static void shell_install_app(const char *argument) {
    char input[128], source[VFS_PATH_MAX], destination[VFS_PATH_MAX];
    u32 n = 0;
    while (argument[n] && n < sizeof(input) - 1) { input[n] = argument[n]; ++n; }
    if (argument[n]) { terminal_write("install: command too long\n"); return; }
    input[n] = 0;
    char *p = input;
    while (*p == ' ' || *p == '\t') ++p;
    char *name = p;
    while (*p && *p != ' ' && *p != '\t') ++p;
    if (*p) *p++ = 0;
    while (*p == ' ' || *p == '\t') ++p;
    char *target = *p ? p : name;
    while (*p && *p != ' ' && *p != '\t') ++p;
    if (*p) { *p++ = 0; while (*p == ' ' || *p == '\t') ++p; if (*p) { shell_help("install"); return; } }
    char fat[11];
    if (!shell_make_fat83(target, fat) || !shell_app_path(name, source, true) ||
        !shell_app_path(target, destination, false)) {
        shell_help("install"); return;
    }
    vfs_node_info info;
    if (vfs_stat(destination, &info)) { terminal_write("install: destination exists\n"); return; }
    if (!vfs_stat(source, &info) || info.type != VFS_NODE_FILE ||
        !info.size || info.size > 64U * 1024U * 1024U) {
        terminal_write("install: staged file not found or invalid size\n"); return;
    }
    vfs_file *in = vfs_open(source, VFS_OPEN_READ);
    if (!in) { terminal_write("install: cannot open source\n"); return; }
    size_t size = (size_t)info.size;
    u8 *data = malloc(size);
    if (!data) { vfs_close(in); terminal_write("install: out of memory\n"); return; }
    size_t read = 0;
    while (read < size) { size_t count = vfs_read(in, data + read, size - read); if (!count || count > size - read) break; read += count; }
    int closed = vfs_close(in);
    elf64_image image;
    if (closed || read != size || elf64_validate(data, size, &image) != ELF64_OK) {
        free(data); terminal_write("install: invalid AngOS executable\n"); return;
    }
    vfs_file *out = vfs_open(destination, VFS_OPEN_WRITE | VFS_OPEN_CREATE);
    if (!out) { free(data); terminal_write("install: cannot create destination\n"); return; }
    size_t written = 0;
    while (written < size) { size_t count = vfs_write(out, data + written, size - written); if (!count || count > size - written) break; written += count; }
    closed = vfs_close(out);
    free(data);
    if (written != size || closed) {
        vfs_remove(destination); terminal_write("install: write failed\n"); return;
    }
    vfs_file *verify = vfs_open(destination, VFS_OPEN_READ);
    if (!verify) {
        vfs_remove(destination);
        terminal_write("install: cannot verify installation\n"); return;
    }
    vfs_file *original = vfs_open(source, VFS_OPEN_READ);
    if (!original) {
        vfs_close(verify); vfs_remove(destination);
        terminal_write("install: cannot reopen source\n"); return;
    }
    bool valid = true;
    u8 a[512], b[512];
    size_t remaining = size;
    while (remaining) {
        size_t n = remaining > sizeof(a) ? sizeof(a) : remaining;
        size_t x = vfs_read(original, a, n), y = vfs_read(verify, b, n);
        if (x != n || y != n) { valid = false; break; }
        for (size_t i = 0; i < n; ++i) if (a[i] != b[i]) { valid = false; break; }
        if (!valid) break;
        remaining -= n;
    }
    int original_close = vfs_close(original);
    int verify_close = vfs_close(verify);
    if (original_close || verify_close) valid = false;
    if (!valid) {
        vfs_remove(destination);
        terminal_write("install: verification failed\n"); return;
    }
    terminal_write("install: installed "); terminal_write(target); terminal_write("\n");
}

void execute_command(const char *cmd) {
    cmd = shell_normalize_command(cmd);
    char expanded_command[128];
    cmd = shell_expand_first_word(cmd, expanded_command, sizeof(expanded_command), false);

    const char *argument = cmd;
    while (*argument && *argument != ' ' && *argument != '\t') ++argument;
    size_t command_length = (size_t)(argument - cmd);
    while (*argument == ' ' || *argument == '\t') ++argument;
    const char *no_args[] = {"tasks", "start", "cls", "ver", "disk", "diskread", "diskinit", "fstest", "fat", "fatls", "pd"};
    if (*argument) {
        for (u64 n = 0; n < sizeof(no_args) / sizeof(no_args[0]); ++n) {
            size_t length = 0;
            while (no_args[n][length]) ++length;
            if (length == command_length && starts_with_local(cmd, no_args[n])) {
                shell_help(no_args[n]);
                return;
            }
        }
    }
    if (strcmp_local(cmd, "delete") == 0 || strcmp_local(cmd, "del") == 0) {
        shell_help("rm");
        return;
    }
    if (starts_with_local(cmd, "delete ")) {
        shell_rm(cmd + 7);
        return;
    }
    if (starts_with_local(cmd, "del ")) {
        shell_rm(cmd + 4);
        return;
    }
    const char *required_help[] = {"v", "stat", "nw", "nwd", "rmd", "rn", "ed", "cp", "rm", "fatcat"};
    for (u64 n = 0; n < sizeof(required_help) / sizeof(required_help[0]); ++n) {
        if (strcmp_local(cmd, required_help[n]) == 0) {
            shell_help(required_help[n]);
            return;
        }
    }
    if (strcmp_local(cmd, "runcheck") == 0) {
        terminal_write("Usage: runcheck <executable> [arguments]\n");
    } else if (starts_with_local(cmd, "runcheck ")) {
        shell_run_app_checked(cmd + 9, true);
    } else if (strcmp_local(cmd, "rcheck") == 0) {
        shell_help("runcheck");
    } else if (starts_with_local(cmd, "rcheck ")) {
        shell_run_app_checked(cmd + 7, true);
    } else if (strcmp_local(cmd, "runcheck") == 0) {
        shell_help("runcheck");
    } else if (starts_with_local(cmd, "runcheck ")) {
        shell_run_app_checked(cmd + 9, true);
    } else if (strcmp_local(cmd, "r") == 0) {
        shell_help("run");
    } else if (starts_with_local(cmd, "r ")) {
        shell_run_app(cmd + 2);
    } else if (strcmp_local(cmd, "i") == 0) {
        shell_help("install");
    } else if (starts_with_local(cmd, "i ")) {
        shell_install_app(cmd + 2);
    } else if (strcmp_local(cmd, "pk") == 0) {
        shell_help("package");
    } else if (starts_with_local(cmd, "pk ")) {
        char package_command[128] = "PKG.ELF ";
        u32 package_length = 8;
        const char *package_args = cmd + 3;
        while (*package_args && package_length < sizeof(package_command) - 1)
            package_command[package_length++] = *package_args++;
        if (*package_args) { terminal_write("package: command too long\n"); return; }
        package_command[package_length] = 0;
        shell_run_app(package_command);
    } else if (strcmp_local(cmd, "h") == 0 ||
        strcmp_local(cmd, "help") == 0) {
        shell_help("");
    } else if (starts_with_local(cmd, "h ")) {
        shell_help(cmd + 2);
    } else if (starts_with_local(cmd, "help ")) {
        shell_help(cmd + 5);
    } else if (strcmp_local(cmd, "start") == 0) {
        shell_help("start");
    } else if (starts_with_local(cmd, "start ")) {
        shell_run_app_background(cmd + 6);
    } else if (strcmp_local(cmd, "tasks") == 0) {
        shell_tasks();
    } else if (strcmp_local(cmd, "stop") == 0) {
        shell_help("stop");
    } else if (starts_with_local(cmd, "stop ")) {
        shell_stop(cmd + 5);
    } else if (strcmp_local(cmd, "cls") == 0) {

        terminal_clear();

    } else if (strcmp_local(cmd, "ver") == 0) {

        terminal_write(
            "AngOS v0.1.0 (x86-64 Architecture)\n"
        );

    } else if (strcmp_local(cmd, "disk") == 0) {

        u64 blocks = 0;

        terminal_write(
            "=== Disk ===\n"
        );

        if (disk_probe(0, &blocks)) {

            terminal_write(
                "ATA primary master: DETECTED\n"
            );

            terminal_write(
                "Sectors: "
            );

            print_u64_decimal(blocks);

            terminal_write("\n");

        } else {

            terminal_write(
                "ATA primary master: NOT DETECTED\n"
            );
        }

    } else if (
        strcmp_local(cmd, "diskread") == 0
    ) {

        u8 sector[512];

        terminal_write(
            "=== Disk Read ===\n"
        );

        if (disk_read_sector(
                0,
                sector,
                0
            )) {

            terminal_write(
                "Sector 0: READ PASS\n"
            );

            terminal_write(
                "Signature: 0x"
            );

            print_u8_hex(sector[510]);
            print_u8_hex(sector[511]);

            terminal_write("\n");

            if (sector[510] == 0x55 &&
                sector[511] == 0xAA) {

                terminal_write(
                    "Boot signature: PRESENT\n"
                );

            } else {

                terminal_write(
                    "Boot signature: NOT FOUND\n"
                );
            }

        } else {

            terminal_write(
                "Sector 0: READ FAIL\n"
            );
        }

    } else if (
        strcmp_local(cmd, "diskinit") == 0
    ) {

        init_disk();

        if (!disktable) {

            terminal_write(
                "Disk table initialization failed\n"
            );

        } else {

            terminal_write(
                "Disk table initialized\n"
            );

            if (disktable[0].parts[0].fs ==
                fat12) {

                terminal_write(
                    "Partition 0: FAT12\n"
                );

            } else if (
                disktable[0].parts[0].fs ==
                fat16
            ) {

                terminal_write(
                    "Partition 0: FAT16\n"
                );

            } else if (
                disktable[0].parts[0].fs ==
                fat32
            ) {

                terminal_write(
                    "Partition 0: FAT32\n"
                );

            } else {

                terminal_write(
                    "Partition 0: UNKNOWN\n"
                );
            }
        }

    } else if (
        strcmp_local(cmd, "fstest") == 0
    ) {

        FILE *fp =
            fopen(
                "|A/EFI/BOOT/BOOTX64.EFI",
                0
            );

        if (!fp) {

            terminal_write(
                "fopen: FAIL\n"
            );

        } else {

            u8 buffer[16];

            terminal_write(
                "fopen: PASS\n"
            );

            terminal_write(
                "File size: "
            );

            print_u64_decimal(fp->size);

            terminal_write(
                " bytes\n"
            );

            size_t read =
                fread(
                    buffer,
                    16,
                    fp
                );

            terminal_write(
                "fread: "
            );

            print_u64_decimal(read);

            terminal_write(
                " bytes\n"
            );

            terminal_write(
                "Data: "
            );

            for (u32 i = 0;
                 i < read;
                 ++i) {

                print_u8_hex(buffer[i]);

                terminal_write(
                    " "
                );
            }

            terminal_write("\n");

            fclose(fp);
        }

    } else if (
        strcmp_local(cmd, "ls") == 0
    ) {

        shell_ls("");

    } else if (
        starts_with_local(cmd, "ls ")
    ) {

        shell_ls(cmd + 3);

    } else if (strcmp_local(cmd, "cd") == 0) {
        shell_change_directory("");
    } else if (starts_with_local(cmd, "cd ")) {
        shell_change_directory(cmd + 3);
    } else if (strcmp_local(cmd, "v") == 0) {

        shell_help("v");

    } else if (
        starts_with_local(cmd, "v ")
    ) {

        const char *name =
            cmd + 2;

        char path[128];

        if (!shell_resolve_path(name, path, sizeof(path))) {
            terminal_write("view: invalid or overly long path\\n");
            return;
        }

        FILE *fp =
            fopen(path, 0);

        if (!fp) {

            terminal_write(
                "view: file not found\n"
            );

        } else {

            u8 buffer[512];

            while (1) {

                size_t read =
                    fread(
                        buffer,
                        sizeof(buffer),
                        fp
                    );

                if (read == 0)
                    break;

                for (u32 j = 0;
                     j < read;
                     ++j) {

                    char c =
                        (char)buffer[j];

                    if (c >= 32 ||
                        c == '\n' ||
                        c == '\r' ||
                        c == '\t') {

                        char out[2];

                        out[0] = c;
                        out[1] = '\0';

                        terminal_write(
                            out
                        );
                    }
                }
            }

            terminal_write("\n");

            fclose(fp);
        }

    } else if (
        starts_with_local(cmd, "stat ")
    ) {

        shell_stat(
            cmd + 5
        );

    } else if (
        starts_with_local(cmd, "nw ")
    ) {

        shell_nw(
            cmd + 3
        );

    } else if (
        strcmp_local(cmd, "nwd") == 0
    ) {

        shell_newdirectory("");

    } else if (
        starts_with_local(cmd, "nwd ")
    ) {

        shell_newdirectory(cmd + 4);

    } else if (
        strcmp_local(cmd, "rmd") == 0
    ) {

        shell_removedirectory("");

    } else if (
        starts_with_local(cmd, "rmd ")
    ) {

        shell_removedirectory(cmd + 4);

    } else if (
        strcmp_local(cmd, "rn") == 0
    ) {

        shell_rename("");

    } else if (
        starts_with_local(cmd, "rn ")
    ) {

        shell_rename(cmd + 3);

    } else if (
        strcmp_local(cmd, "ec") == 0
    ) {

        shell_ec("");

    } else if (
        starts_with_local(cmd, "ec ")
    ) {

        shell_ec(cmd + 3);

    } else if (
        strcmp_local(cmd, "ed") == 0
    ) {

        shell_ed("");

    } else if (
        starts_with_local(cmd, "ed ")
    ) {

        shell_ed(cmd + 3);

    } else if (
        strcmp_local(cmd, "cp") == 0
    ) {

        shell_cp("");

    } else if (
        starts_with_local(cmd, "cp ")
    ) {

        shell_cp(cmd + 3);

    } else if (strcmp_local(cmd, "rm") == 0) {
        shell_rm("");
    } else if (starts_with_local(cmd, "rm ")) {
        shell_rm(cmd + 3);
    } else if (strcmp_local(cmd, "wt") == 0 || strcmp_local(cmd, "watchtower") == 0) {
        shell_wt("");
    } else if (starts_with_local(cmd, "wt ")) {
        shell_wt(cmd + 3);
    } else if (starts_with_local(cmd, "watchtower ")) {
        shell_wt(cmd + 11);

    } else if (
        strcmp_local(cmd, "fat") == 0
    ) {

        int type =
            fat_detect(0);

        if (type == 12)
            terminal_write(
                "FAT12 filesystem detected\n"
            );
        else if (type == 16)
            terminal_write(
                "FAT16 filesystem detected\n"
            );
        else if (type == 32)
            terminal_write(
                "FAT32 filesystem detected\n"
            );
        else
            terminal_write(
                "FAT filesystem not detected\n"
            );

    } else if (
        strcmp_local(cmd, "fatls") == 0
    ) {

        if (!fat_list_root(0))
            terminal_write(
                "Unable to read FAT16 root directory\n"
            );

    } else if (
        starts_with_local(cmd, "fatcat ")
    ) {

        const char *filename =
            cmd + 7;

        if (!fat_cat(0, filename))
            terminal_write(
                "Unable to read file\n"
            );

    } else if (strcmp_local(cmd, "pd") == 0) {
        if (!power_available()) {
            terminal_write("powerdown: firmware power-off service is unavailable.\n");
        } else {
            terminal_write("Powering down AngOS safely...\n");
            u32 file_errors = fs_shutdown();
            if (file_errors != 0) {
                terminal_write("powerdown: a file could not be saved or closed. Shutdown cancelled.\n");
            } else {
                u32 disk_errors = disk_flush_all();
                if (disk_errors != 0) {
                    terminal_write("powerdown: a drive could not flush cached writes. Shutdown cancelled.\n");
                } else {
                    terminal_write("Powering off AngOS...\n");
                    system_powerdown();
                }
            }
        }
    } else if (cmd[0] != '\0') {

        terminal_write("Unknown or unsupported command.\n");
        if (strcmp_local(cmd, "cd") == 0 || starts_with_local(cmd, "cd "))
            shell_help("cd");
        else
            terminal_write("Type 'h' to see available commands.\n");
    }
}

void kernel_main(void) {
    char input_buf[128];

    terminal_write(
        "\n=== AngOS Command Shell ===\n"
    );

    terminal_write(
        "Type 'h' to get started.\n\n"
    );

    while (1) {

        terminal_write("AngOS");
        if (shell_current_directory[0]) {
            terminal_write(":");
            terminal_write(shell_current_directory);
        }
        terminal_write("> ");

        keyboard_gets(
            input_buf,
            sizeof(input_buf)
        );

        execute_command(
            input_buf
        );
    }
}
