/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Files and paths, Win32. The C runtime's narrow functions (fopen, remove)
 * read a path in the ANSI code page, not UTF-8: every path goes to the -W
 * functions as UTF-16 instead.
 */
#include "core/os/os_file.h"
#include "core/os/os_library.h"
#include "core/os/os_memory.h"
#include "core/os/win32/win32_error.h"
#include "core/os/win32/win32_file.h"
#include "core/os/win32/win32_utf8.h"

#include <reborn/core/assert.h>
#include <reborn/core/clock.h>
#include <reborn/core/file.h>
#include <reborn/core/log.h>

#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>
/* CoTaskMemFree, for the path SHGetKnownFolderPath returns (ole32, linked for WASAPI). */
#include <objbase.h>

#include <errno.h>
#include <fcntl.h>
#include <io.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

/*
 * UTF-16 units: a text never has more than its UTF-8 bytes. On the stack, 8 KiB
 * each: paths are short-lived and a heap allocation per open would be worse.
 */
#define WIN32_PATH_WIDE_MAX ((int)RB_FILE_PATH_MAX)

/*
 * How long a replace insists while another program holds one of the two files.
 * An antivirus may open one just written. Refusals measured lasted 5-35 ms: the
 * limit leaves room for a slower machine.
 */
#define WIN32_REPLACE_WAIT_NS  (250 * RB_NS_PER_MS)
#define WIN32_REPLACE_PAUSE_NS (5 * RB_NS_PER_MS)

/* ============================================================================
 * Conversions
 * ========================================================================== */

/* False, errno set, for malformed UTF-8 (EILSEQ) or a path too long (ENAMETOOLONG). */
static bool win32_path_to_wide(const char *path, wchar_t *out) {
    if (!rb_win32_utf8_to_wide(rb_string_from_cstr(path), out, WIN32_PATH_WIDE_MAX)) {
        errno = GetLastError() == ERROR_INSUFFICIENT_BUFFER ? ENAMETOOLONG : EILSEQ;
        return false;
    }
    return true;
}

/*
 * A path from the OS into UTF-8, its '\' turned into '/' like the engine's own
 * paths. Not a "\\?\" one: that prefix turns off the parsing that accepts '/'.
 * The length, or 0 (logged as `what`).
 */
static usize win32_path_from_wide(const wchar_t *wide, char *out, usize size, const char *what) {
    int capacity = size > (usize)INT_MAX ? INT_MAX : (int)size;
    int written = rb_win32_wide_to_utf8(wide, out, capacity);
    if (written == 0) {
        RB_LOG_ERROR("%s: not valid UTF-16 or longer than %zu bytes", what, size - 1);
        out[0] = '\0';
        return 0;
    }
    if (wcsncmp(wide, L"\\\\?\\", 4) != 0) {
        for (char *c = out; *c != '\0'; ++c) {
            if (*c == '\\') {
                *c = '/';
            }
        }
    }
    return (usize)written - 1;
}

/* What GetLastError said, as the errno that C's own function would have set. */
static int win32_errno_of(DWORD error) {
    switch (error) {
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND:
    case ERROR_BAD_NETPATH:
    case ERROR_BAD_NET_NAME:
        return ENOENT;
    case ERROR_ACCESS_DENIED:
    case ERROR_SHARING_VIOLATION:
    case ERROR_LOCK_VIOLATION:
        return EACCES;
    case ERROR_FILE_EXISTS:
    case ERROR_ALREADY_EXISTS:
        return EEXIST;
    case ERROR_NOT_SAME_DEVICE:
        return EXDEV;
    case ERROR_INVALID_NAME:
    case ERROR_DIRECTORY:
        return EINVAL;
    case ERROR_TOO_MANY_OPEN_FILES:
        return EMFILE;
    case ERROR_FILENAME_EXCED_RANGE:
        return ENAMETOOLONG;
    case ERROR_DISK_FULL:
    case ERROR_HANDLE_DISK_FULL:
        return ENOSPC;
    default:
        return EIO;
    }
}

/* ============================================================================
 * Files
 * ========================================================================== */

/* What each mode asks of the system, and of the C runtime's stream over it. */
typedef struct win32_open_mode {
    const char *mode;
    DWORD       access;
    DWORD       creation;
    int         flags;
    const char *stream_mode;
} win32_open_mode;

static const win32_open_mode WIN32_OPEN_MODES[] = {
    {"rb", GENERIC_READ, OPEN_EXISTING, _O_RDONLY | _O_BINARY, "rb"},
    {"wb", GENERIC_WRITE, CREATE_ALWAYS, _O_WRONLY | _O_BINARY, "wb"},
    {"wbx", GENERIC_WRITE, CREATE_NEW, _O_WRONLY | _O_BINARY, "wb"},
    /* Without FILE_WRITE_DATA every write goes to the end, whoever else writes there. */
    {"ab", FILE_GENERIC_WRITE & ~(DWORD)FILE_WRITE_DATA, OPEN_ALWAYS,
     _O_WRONLY | _O_APPEND | _O_BINARY, "ab"},
};

/*
 * Not _wfopen: it lets others read and write the file (the log can be read
 * live), but not rename or remove it, as they can on Linux. That takes
 * FILE_SHARE_DELETE, which only CreateFileW gives; the C runtime's stream is
 * then made over its handle.
 */
FILE *rb_os_file_open(const char *path, const char *mode) {
    RB_ASSERT(path != NULL && mode != NULL);
    const win32_open_mode *open = NULL;
    for (usize i = 0; i < RB_ARRAY_COUNT(WIN32_OPEN_MODES); ++i) {
        if (strcmp(mode, WIN32_OPEN_MODES[i].mode) == 0) {
            open = &WIN32_OPEN_MODES[i];
        }
    }
    RB_ASSERT_MSG(open != NULL, "mode \"%s\"", mode);
    wchar_t wide[WIN32_PATH_WIDE_MAX];
    if (!win32_path_to_wide(path, wide)) {
        return NULL;
    }
    HANDLE handle =
        CreateFileW(wide, open->access, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                    NULL, open->creation, FILE_ATTRIBUTE_NORMAL, NULL);
    if (handle == INVALID_HANDLE_VALUE) {
        errno = win32_errno_of(GetLastError());
        return NULL;
    }
    /* Each one owns what it was made over: closing the stream closes the handle. */
    int descriptor = _open_osfhandle((intptr_t)handle, open->flags);
    if (descriptor < 0) {
        CloseHandle(handle);
        return NULL;
    }
    FILE *file = _fdopen(descriptor, open->stream_mode);
    if (file == NULL) {
        _close(descriptor);
    }
    return file;
}

bool rb_os_file_get_size(FILE *file, u64 *size) {
    RB_ASSERT(file != NULL && size != NULL);
    /* The underscore names: with -std=c17 the CRT hides fileno and fstat. */
    struct _stat64 info;
    if (_fstat64(_fileno(file), &info) != 0 || (info.st_mode & _S_IFMT) != _S_IFREG) {
        return false;
    }
    *size = (u64)info.st_size;
    return true;
}

bool rb_os_file_sync(FILE *file) {
    RB_ASSERT(file != NULL);
    if (fflush(file) != 0) {
        return false;
    }
    /* The OS's handle under the C runtime's descriptor: FlushFileBuffers wants it. */
    HANDLE handle = (HANDLE)_get_osfhandle(_fileno(file));
    if (handle == INVALID_HANDLE_VALUE) {
        errno = EBADF;
        return false;
    }
    if (!FlushFileBuffers(handle)) {
        errno = win32_errno_of(GetLastError());
        return false;
    }
    return true;
}

/*
 * MoveFileExW, within one volume: the directory entry changes in one step.
 *
 * It fails while another process holds `to` open, or `from` without sharing
 * deletion. Most let go at once, so it is tried again for a while: giving up
 * would lose a player's save. A file that can never be moved or replaced (read
 * only, a folder) gives the same error and costs the whole wait.
 */
static bool win32_move(const char *from, const char *to, DWORD flags) {
    RB_ASSERT(from != NULL && to != NULL);
    wchar_t wide_from[WIN32_PATH_WIDE_MAX];
    wchar_t wide_to[WIN32_PATH_WIDE_MAX];
    if (!win32_path_to_wide(from, wide_from) || !win32_path_to_wide(to, wide_to)) {
        return false;
    }
    u64 start = rb_time_now();
    while (!MoveFileExW(wide_from, wide_to, flags)) {
        DWORD error = GetLastError();
        bool  held = error == ERROR_ACCESS_DENIED || error == ERROR_SHARING_VIOLATION;
        if (!held || rb_time_now() - start >= WIN32_REPLACE_WAIT_NS) {
            errno = win32_errno_of(error);
            return false;
        }
        rb_time_sleep(WIN32_REPLACE_PAUSE_NS);
    }
    return true;
}

/*
 * C's rename refuses a target that exists on Windows. WRITE_THROUGH returns once
 * the move is on the disk, not only in the cache.
 */
bool rb_os_file_replace(const char *from, const char *to) {
    return win32_move(from, to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}

bool rb_os_file_move(const char *from, const char *to) {
    return win32_move(from, to, 0);
}

bool rb_os_file_remove(const char *path) {
    RB_ASSERT(path != NULL);
    wchar_t wide[WIN32_PATH_WIDE_MAX];
    return win32_path_to_wide(path, wide) && _wremove(wide) == 0;
}

bool rb_os_dir_create(const char *path) {
    RB_ASSERT(path != NULL);
    wchar_t wide[WIN32_PATH_WIDE_MAX];
    if (!win32_path_to_wide(path, wide)) {
        return false;
    }
    if (CreateDirectoryW(wide, NULL)) {
        return true;
    }
    DWORD error = GetLastError();
    if (error == ERROR_ALREADY_EXISTS) {
        /* A file of that name exists too: only a folder will do. */
        DWORD attributes = GetFileAttributesW(wide);
        if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
            return true;
        }
        errno = EEXIST;
        return false;
    }
    errno = win32_errno_of(error);
    return false;
}

/* ============================================================================
 * Paths
 * ========================================================================== */

usize rb_os_get_executable_path(char *out, usize size) {
    RB_ASSERT(out != NULL && size > 0);
    wchar_t wide[WIN32_PATH_WIDE_MAX];
    DWORD   length = GetModuleFileNameW(NULL, wide, (DWORD)WIN32_PATH_WIDE_MAX);
    if (length == 0) {
        RB_WIN32_LOG_LAST_ERROR("GetModuleFileNameW");
        out[0] = '\0';
        return 0;
    }
    /* A path cut to the buffer comes back as long as the buffer: no other way to tell. */
    if (length >= (DWORD)WIN32_PATH_WIDE_MAX) {
        RB_LOG_ERROR("Executable path: longer than %d UTF-16 units", WIN32_PATH_WIDE_MAX - 1);
        out[0] = '\0';
        return 0;
    }
    return win32_path_from_wide(wide, out, size, "Executable path");
}

usize rb_os_get_current_dir(char *out, usize size) {
    RB_ASSERT(out != NULL && size > 0);
    wchar_t wide[WIN32_PATH_WIDE_MAX];
    /* The length without the terminator, or, when the buffer is too small, the size it needs. */
    DWORD length = GetCurrentDirectoryW((DWORD)WIN32_PATH_WIDE_MAX, wide);
    if (length == 0) {
        RB_WIN32_LOG_LAST_ERROR("GetCurrentDirectoryW");
        out[0] = '\0';
        return 0;
    }
    if (length >= (DWORD)WIN32_PATH_WIDE_MAX) {
        RB_LOG_ERROR("Current directory: longer than %d UTF-16 units", WIN32_PATH_WIDE_MAX - 1);
        out[0] = '\0';
        return 0;
    }
    return win32_path_from_wide(wide, out, size, "Current directory");
}

/* SHGetKnownFolderPath's type (shlobj.h): looked up, not linked, as CommandLineToArgvW below. */
typedef HRESULT(WINAPI *win32_get_known_folder_path)(const GUID *id, DWORD flags, HANDLE token,
                                                     wchar_t **path);

/*
 * FOLDERID_RoamingAppData, from knownfolders.h: written here, as defining it
 * there would need INITGUID or uuid.lib for one constant.
 */
static const GUID WIN32_FOLDER_ROAMING_APP_DATA = {
    0x3EB685DB, 0x65F9, 0x4CF6, {0xA0, 0x3A, 0xE3, 0xEF, 0x65, 0x72, 0x9F, 0x3D}};

/*
 * The known folder, not %APPDATA%: a variable can be missing (a service) or
 * changed by whoever starts the game; the shell's answer is the user's folder.
 */
usize rb_os_get_user_data_dir(char *out, usize size) {
    RB_ASSERT(out != NULL && size > 0);
    out[0] = '\0';
    rb_os_library *shell = rb_os_library_open("shell32.dll");
    if (shell == NULL) {
        return 0;
    }
    rb_os_proc proc = rb_os_library_symbol(shell, "SHGetKnownFolderPath");
    usize      length = 0;
    if (proc == NULL) {
        RB_LOG_ERROR("User data folder: shell32 has no SHGetKnownFolderPath");
    } else {
        wchar_t *wide = NULL;
        HRESULT  result =
            ((win32_get_known_folder_path)proc)(&WIN32_FOLDER_ROAMING_APP_DATA, 0, NULL, &wide);
        if (SUCCEEDED(result)) {
            length = win32_path_from_wide(wide, out, size, "User data folder");
        } else {
            RB_LOG_ERROR("User data folder: SHGetKnownFolderPath failed (0x%08lX)",
                         (unsigned long)result);
        }
        /* Freed whether it succeeded or not, as its documentation asks; NULL is fine. */
        CoTaskMemFree(wide);
    }
    rb_os_library_close(shell);
    return length;
}

/* ============================================================================
 * Command line
 * ========================================================================== */

/* CommandLineToArgvW's type (shellapi.h): the function is looked up, not linked. */
typedef wchar_t **(WINAPI *win32_command_line_to_argv)(const wchar_t *command_line, int *count);

/*
 * The command line split by CommandLineToArgvW, LocalFree'd by the caller.
 * shell32 is opened here and closed again instead of linked: a linked DLL is
 * loaded into every process at startup with everything it imports, and
 * shell32 brings many; only main's arguments need it, once.
 */
static wchar_t **win32_split_wide(const wchar_t *command_line, int *count) {
    rb_os_library *shell = rb_os_library_open("shell32.dll");
    if (shell == NULL) {
        return NULL;
    }
    rb_os_proc proc = rb_os_library_symbol(shell, "CommandLineToArgvW");
    wchar_t  **wide = NULL;
    if (proc != NULL) {
        /* Back to its real type before the call (os_library.h). */
        wide = ((win32_command_line_to_argv)proc)(command_line, count);
    }
    /* The result lives in a LocalAlloc block: it outlives the library. */
    rb_os_library_close(shell);
    return wide;
}

char **rb_win32_args_split(const wchar_t *command_line, int *argc) {
    RB_ASSERT(command_line != NULL && argc != NULL);
    int       count = 0;
    wchar_t **wide = win32_split_wide(command_line, &count);
    if (wide == NULL) {
        return NULL;
    }
    /* Two passes: the sizes first, so the table and the text share one block. */
    usize text_size = 0;
    for (int i = 0; i < count; ++i) {
        int bytes = rb_win32_wide_to_utf8(wide[i], NULL, 0);
        if (bytes == 0) {
            LocalFree(wide);
            return NULL;
        }
        text_size += (usize)bytes;
    }
    usize  table_size = ((usize)count + 1) * sizeof(char *);
    char **argv = rb_os_heap_alloc(table_size + text_size, _Alignof(char *));
    if (argv == NULL) {
        LocalFree(wide);
        return NULL;
    }
    char *text = (char *)argv + table_size;
    char *end = text + text_size;
    for (int i = 0; i < count; ++i) {
        argv[i] = text;
        text += rb_win32_wide_to_utf8(wide[i], text, (int)(end - text));
    }
    argv[count] = NULL;
    /* CommandLineToArgvW's block, one LocalAlloc for the table and the strings. */
    LocalFree(wide);
    *argc = count;
    return argv;
}

char **rb_os_args_utf8(int argc, char **argv, int *utf8_argc) {
    RB_ASSERT(utf8_argc != NULL);
    *utf8_argc = argc;
    /*
     * Only main's own arguments are in the ANSI code page, and only they come
     * from the command line: an argv a test builds is already UTF-8. __argv is
     * the table the C runtime passed to main.
     */
    if (argv == NULL || argv != __argv) {
        return argv;
    }
    int    count = 0;
    char **utf8 = rb_win32_args_split(GetCommandLineW(), &count);
    if (utf8 == NULL) {
        RB_LOG_WARN("Command line: cannot convert it to UTF-8, arguments stay in the ANSI code "
                    "page");
        return argv;
    }
    *utf8_argc = count;
    return utf8;
}

void rb_os_args_free(char **argv, char **utf8_argv) {
    if (utf8_argv != NULL && utf8_argv != argv) {
        rb_os_heap_free(utf8_argv);
    }
}
