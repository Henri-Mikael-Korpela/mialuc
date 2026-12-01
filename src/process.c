// `isatty` is POSIX, which the C99 mode of the compiler hides unless this says that it is wanted.
// It must come before the first include.
#ifndef _WIN32
#define _POSIX_C_SOURCE 200112L
#endif

#include <assert.h>
#include <iso646.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mialu/common_types.h>
#include <mialu/process.h>
#include <mialu/str.h>

static int  process_name_compare (void const *left, void const *right);
static bool process_name_add     (Process_Directory_Result *result, Str name, Str suffix,
                                  Array_Slice name_buffer, size_t *names_length,
                                  Array_Slice entry_buffer);

#ifdef _WIN32

#include <windows.h>

enum {
    /**
     * The longest path that the system functions below take, and room for the suffix that is added.
     */
    PROCESS_PATH_SIZE_BYTES = MAX_PATH + 8,
    /**
     * The longest command line that `CreateProcess` takes is 32767 characters and the zero after
     * them.
     */
    PROCESS_COMMAND_LINE_SIZE_BYTES = 32768,
};

/**
 * Makes the name of a new file in the directory for temporary files, which ends with `.exe`. The
 * system makes a file with a name that no other has and the name is that with the suffix, so that
 * the system does not mistake the program for something else to open. Returns false when the
 * directory or the name could not be had.
 */
static bool process_temporary_path_make(char *path, char *placeholder) {
    char directory[MAX_PATH + 1] = {0};
    DWORD directory_length = GetTempPathA(sizeof(directory), directory);
    if (directory_length == 0 || directory_length > MAX_PATH) {
        return false;
    }
    // The placeholder is the file that the system made, and the program is written next to it.
    if (GetTempFileNameA(directory, "mia", 0, placeholder) == 0) {
        return false;
    }
    size_t placeholder_length = strlen(placeholder);
    if (placeholder_length + sizeof(".exe") > PROCESS_PATH_SIZE_BYTES) {
        return false;
    }
    memcpy(path, placeholder, placeholder_length);
    memcpy(path + placeholder_length, ".exe", sizeof(".exe"));
    return true;
}

/**
 * Writes `program` to a new file at `path`. Returns false when it cannot be written completely.
 */
static bool process_file_write(char const *path, Array_Slice program) {
    // Binary mode so that Windows does not turn the byte 0x0A into a line ending.
    FILE *file = fopen(path, "wb");
    if (file == NULL) {
        return false;
    }
    size_t written = fwrite(program.elements, sizeof(byte), program.length, file);
    bool is_close_error = fclose(file) != 0;
    return written == program.length && not is_close_error;
}

/**
 * Appends `text` to the command line `line`, which has room for `capacity` characters with the zero
 * after them, at `*length`, quoted so that the runtime of C reads it back as one argument: it is
 * between double quotes when it is empty or has a space, a tab or a double quote, a double quote in
 * it has a backslash before it, and so do the backslashes before a double quote or before the quote
 * that ends it, doubled. A space separates it from what is before it, unless it is the first.
 * Returns false when it does not fit.
 */
static bool process_argument_append(char *line, size_t capacity, size_t *length, char const *text) {
    bool is_quoted = text[0] == '\0';
    for (size_t i = 0; text[i] != '\0'; i += 1) {
        is_quoted = is_quoted || text[i] == ' ' || text[i] == '\t' || text[i] == '"';
    }

    size_t needed = 0;
    size_t backslashes = 0;
    for (size_t i = 0; text[i] != '\0'; i += 1) {
        if (text[i] == '\\') {
            backslashes += 1;
            needed += 1;
        } else if (text[i] == '"') {
            // The backslashes before a double quote are doubled, and the quote has one of its own.
            needed += backslashes + 2;
            backslashes = 0;
        } else {
            backslashes = 0;
            needed += 1;
        }
    }
    if (is_quoted) {
        needed += 2 + backslashes;
    }
    size_t separator = *length > 0 ? 1 : 0;
    if (needed + separator > capacity - *length) {
        return false;
    }

    if (separator == 1) {
        line[*length] = ' ';
        *length += 1;
    }
    if (is_quoted) {
        line[*length] = '"';
        *length += 1;
    }
    backslashes = 0;
    for (size_t i = 0; text[i] != '\0'; i += 1) {
        if (text[i] == '\\') {
            backslashes += 1;
        } else if (text[i] == '"') {
            for (size_t j = 0; j < backslashes; j += 1) {
                line[*length] = '\\';
                *length += 1;
            }
            line[*length] = '\\';
            *length += 1;
            backslashes = 0;
        } else {
            backslashes = 0;
        }
        line[*length] = text[i];
        *length += 1;
    }
    if (is_quoted) {
        for (size_t j = 0; j < backslashes; j += 1) {
            line[*length] = '\\';
            *length += 1;
        }
        line[*length] = '"';
        *length += 1;
    }
    line[*length] = '\0';
    return true;
}

Process_Result process_run_executable(Array_Slice program, char const *const *arguments,
                                      size_t argument_count) {
    assert(program.elements != NULL);
    assert(program.length > 0);
    assert(arguments != NULL || argument_count == 0);

    Process_Result result = {.exit_code = 0, .status = PROCESS_STATUS_FILE_FAILED};
    char path[PROCESS_PATH_SIZE_BYTES] = {0};
    char placeholder[PROCESS_PATH_SIZE_BYTES] = {0};
    if (not process_temporary_path_make(path, placeholder)) {
        return result;
    }

    // The command line is the name of the program and the arguments. The system takes at most 32767
    // characters, and writes to the memory of what it is given.
    static char command_line[PROCESS_COMMAND_LINE_SIZE_BYTES];
    size_t command_line_length = 0;
    command_line[0] = '\0';
    bool is_command_line_made =
        process_argument_append(command_line, sizeof(command_line) - 1, &command_line_length, path);
    for (size_t i = 0; i < argument_count && is_command_line_made; i += 1) {
        is_command_line_made = process_argument_append(command_line, sizeof(command_line) - 1,
                                                       &command_line_length, arguments[i]);
    }
    if (not is_command_line_made) {
        result.status = PROCESS_STATUS_ARGUMENTS_TOO_LONG;
        (void)DeleteFileA(placeholder);
        return result;
    }

    if (process_file_write(path, program)) {
        // The program shares the standard streams of this process, so its output appears where the
        // output of the compiler would, also when it is redirected to a file or a pipe.
        STARTUPINFOA startup = {0};
        startup.cb = sizeof(startup);
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
        startup.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
        startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);
        PROCESS_INFORMATION process = {0};

        result.status = PROCESS_STATUS_START_FAILED;
        if (CreateProcessA(path, command_line, NULL, NULL, TRUE, 0, NULL, NULL, &startup,
                           &process)) {
            DWORD exit_code = 0;
            if (WaitForSingleObject(process.hProcess, INFINITE) == WAIT_OBJECT_0 &&
                GetExitCodeProcess(process.hProcess, &exit_code)) {
                // The exit code is 32 bits, and an `int` by convention; the cast keeps the bits.
                result.exit_code = (int32_t)exit_code;
                result.status = PROCESS_STATUS_OK;
            }
            CloseHandle(process.hThread);
            CloseHandle(process.hProcess);
        }
    }

    // Failing to delete leaves a file in the temporary directory, which the system cleans up, and
    // there is nothing else to do about it, so the result is not checked.
    (void)DeleteFileA(path);
    (void)DeleteFileA(placeholder);
    return result;
}

Process_Directory_Result process_directory_files(char const *folder, Str suffix,
                                                 Array_Slice name_buffer,
                                                 Array_Slice entry_buffer) {
    assert(folder != NULL);
    assert(name_buffer.elements != NULL);
    assert(entry_buffer.elements != NULL);

    Process_Directory_Result result = {.count = 0,
                                       .status = PROCESS_DIRECTORY_STATUS_UNREADABLE};
    char pattern[PROCESS_PATH_SIZE_BYTES] = {0};
    int length = snprintf(pattern, sizeof(pattern), "%s*", folder);
    if (length < 0 || (size_t)length >= sizeof(pattern)) {
        return result;
    }
    WIN32_FIND_DATAA found;
    HANDLE search = FindFirstFileA(pattern, &found);
    if (search == INVALID_HANDLE_VALUE) {
        return result;
    }
    result.status = PROCESS_DIRECTORY_STATUS_OK;
    size_t names_length = 0;
    // Each file is listed once, and the list ends when a buffer of the names is full.
    do {
        if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
            continue;
        }
        Str name = str_make(found.cFileName, strlen(found.cFileName));
        if (not process_name_add(&result, name, suffix, name_buffer, &names_length,
                                 entry_buffer)) {
            break;
        }
    } while (FindNextFileA(search, &found));
    (void)FindClose(search);
    qsort(entry_buffer.elements, result.count, sizeof(Str), process_name_compare);
    return result;
}

bool process_file_names_equal(Str first, Str second) {
    if (first.length != second.length) {
        return false;
    }
    for (size_t i = 0; i < first.length; i += 1) {
        char a = first.bytes[i];
        char b = second.bytes[i];
        if (a >= 'A' && a <= 'Z') {
            a = (char)(a - 'A' + 'a');
        }
        if (b >= 'A' && b <= 'Z') {
            b = (char)(b - 'A' + 'a');
        }
        if (a != b) {
            return false;
        }
    }
    return true;
}

Str process_path_absolute(char const *path, Array_Slice buffer) {
    assert(path != NULL);
    assert(buffer.elements != NULL);

    // The size that the function takes is a `DWORD`, and a path is far shorter than one.
    DWORD capacity = (DWORD)buffer.length;
    if (buffer.length > MAXDWORD) {
        capacity = MAXDWORD;
    }
    // The length does not count the zero after the path. A path that does not fit gives the size
    // that it needs instead, which counts the zero, so it is not below the capacity.
    DWORD length = GetFullPathNameA(path, capacity, buffer.elements, NULL);
    if (length == 0 || length >= capacity) {
        return STR_EMPTY;
    }
    return str_make(buffer.elements, length);
}

bool process_standard_error_has_color(void) {
    char const *no_color = getenv("NO_COLOR");
    if (no_color != NULL && no_color[0] != '\0') {
        return false;
    }
    HANDLE handle = GetStdHandle(STD_ERROR_HANDLE);
    DWORD mode = 0;
    // A pipe or a file is not a console, and has no use for colors.
    if (handle == INVALID_HANDLE_VALUE || handle == NULL || not GetConsoleMode(handle, &mode)) {
        return false;
    }
    // The console of Windows shows the escape sequences of colors only when it is asked to. The
    // mode stays for the rest of the run, which is fine because the compiler prints its errors
    // and ends, and does not run the program after one.
    DWORD const virtual_terminal_processing = 0x0004;
    return SetConsoleMode(handle, mode | virtual_terminal_processing) != 0;
}

Str process_executable_directory(Array_Slice buffer) {
    assert(buffer.elements != NULL);

    DWORD capacity = (DWORD)buffer.length;
    if (buffer.length > MAXDWORD) {
        capacity = MAXDWORD;
    }
    // The length does not count the zero. A path that does not fit is cut, and the length is then
    // the capacity.
    DWORD length = GetModuleFileNameA(NULL, buffer.elements, capacity);
    if (length == 0 || length >= capacity) {
        return STR_EMPTY;
    }
    char *bytes = buffer.elements;
    while (length > 0 && bytes[length - 1] != '\\' &&bytes[length - 1] != '/') {
        length -= 1;
    }
    // Without the separator, so that the directory can be written like any other.
    if (length > 0) {
        length -= 1;
    }
    return str_make(bytes, length);
}

#else

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

enum {
    /**
     * The longest path of a file that is listed, with the zero after it.
     */
    PROCESS_PATH_SIZE_BYTES = 4096,
};

Process_Directory_Result process_directory_files(char const *folder, Str suffix,
                                                 Array_Slice name_buffer,
                                                 Array_Slice entry_buffer) {
    assert(folder != NULL);
    assert(name_buffer.elements != NULL);
    assert(entry_buffer.elements != NULL);

    Process_Directory_Result result = {.count = 0,
                                       .status = PROCESS_DIRECTORY_STATUS_UNREADABLE};
    DIR *directory = opendir(folder[0] == '\0' ? "." : folder);
    if (directory == NULL) {
        return result;
    }
    result.status = PROCESS_DIRECTORY_STATUS_OK;
    size_t names_length = 0;
    // Each file is listed once, and the list ends when a buffer of the names is full.
    for (struct dirent *found = readdir(directory); found != NULL;
         found = readdir(directory)) {
        char path[PROCESS_PATH_SIZE_BYTES] = {0};
        int length = snprintf(path, sizeof(path), "%s%s", folder, found->d_name);
        struct stat status;
        if (length < 0 || (size_t)length >= sizeof(path) || stat(path, &status) != 0 ||
            S_ISDIR(status.st_mode)) {
            continue;
        }
        Str name = str_make(found->d_name, strlen(found->d_name));
        if (not process_name_add(&result, name, suffix, name_buffer, &names_length,
                                 entry_buffer)) {
            break;
        }
    }
    (void)closedir(directory);
    qsort(entry_buffer.elements, result.count, sizeof(Str), process_name_compare);
    return result;
}

bool process_file_names_equal(Str first, Str second) {
    return str_equals(first, second);
}

bool process_standard_error_has_color(void) {
    char const *no_color = getenv("NO_COLOR");
    if (no_color != NULL && no_color[0] != '\0') {
        return false;
    }
    // A terminal that says that it is "dumb" does not take escape sequences.
    char const *terminal = getenv("TERM");
    if (terminal == NULL || strcmp(terminal, "dumb") == 0) {
        return false;
    }
    return isatty(STDERR_FILENO) != 0;
}

Str process_executable_directory(Array_Slice buffer) {
    assert(buffer.elements != NULL);

    return STR_EMPTY;
}

Process_Result process_run_executable(Array_Slice program, char const *const *arguments,
                                      size_t argument_count) {
    assert(program.elements != NULL);
    assert(program.length > 0);
    (void)arguments;
    (void)argument_count;

    return (Process_Result){.exit_code = 0, .status = PROCESS_STATUS_UNSUPPORTED};
}

Str process_path_absolute(char const *path, Array_Slice buffer) {
    assert(path != NULL);
    assert(buffer.elements != NULL);

    return str_make(path, strlen(path));
}

#endif

/**
 * Adds `name` to the files that `result` lists, when it ends with `suffix` and does not start with
 * a dot: its bytes go to `name_buffer` after the `*names_length` that are used, and a view of them
 * to `entry_buffer`. Returns false after it set the status when there is no room.
 */
static bool process_name_add(Process_Directory_Result *result, Str name, Str suffix,
                             Array_Slice name_buffer, size_t *names_length,
                             Array_Slice entry_buffer) {
    if (name.length <= suffix.length || name.bytes[0] == '.' ||
        not process_file_names_equal(
            str_make(name.bytes + name.length - suffix.length, suffix.length), suffix)) {
        return true;
    }
    if (result->count == entry_buffer.length ||
        name.length > name_buffer.length - *names_length) {
        result->status = PROCESS_DIRECTORY_STATUS_TOO_MANY;
        return false;
    }
    char *place = (char *)name_buffer.elements + *names_length;
    memcpy(place, name.bytes, name.length);
    *names_length += name.length;
    ((Str *)entry_buffer.elements)[result->count] = str_make(place, name.length);
    result->count += 1;
    return true;
}

/**
 * Compares two `Str` for `qsort`, by their bytes.
 */
static int process_name_compare(void const *left, void const *right) {
    Str const *first = left;
    Str const *second = right;
    size_t length = first->length < second->length ? first->length : second->length;
    int order = memcmp(first->bytes, second->bytes, length);
    if (order != 0) {
        return order;
    }
    return (first->length > second->length) - (first->length < second->length);
}
