/*
 * Stateless OS services (ADR 0008): usable before rb_platform_startup and
 * without a platform state, because the logger and asserts need them from the
 * first line of main(). Implemented by win32/win32_os.c and linux/linux_os.c,
 * virtual memory and the aligned heap by win32/win32_memory.c and
 * linux/linux_memory.c.
 */
#ifndef RB_PLATFORM_OS_H
#define RB_PLATFORM_OS_H

#include <reborn/defines.h>

#include <stdio.h>

/*
 * A process without a console of its own (a Windows release build, ADR 0050)
 * joins the one of the terminal it was started from, so stdout and stderr show
 * there; redirected ones stay as they are. False when nobody can read them: it
 * was started with a double click. Before anything is written to either. On
 * Linux there is nothing to join: always true.
 */
bool rb_platform_console_attach(void);

/*
 * Prepares stderr for log output and reports whether it is a terminal that
 * shows ANSI colors. False when redirected to a file or a pipe (ctest): escape
 * codes would end up as garbage in the captured text.
 */
bool rb_platform_console_init(void);

/* Writes UTF-8 text to stderr as is: no conversion of the caller's encoding needed. */
void rb_platform_console_write(const char *text, usize length);

bool rb_platform_debugger_attached(void);

/* The longest text of an error box, in bytes, terminator included: a longer one may not show. */
#define RB_PLATFORM_ERROR_TEXT_MAX 4096u

/*
 * A message the player must see when no window of ours can show it (UTF-8):
 * the system's error box on Windows, returning once it is closed. Nothing on
 * Linux: X11 has no such box, the log is all there is.
 */
void rb_platform_show_error(const char *title, const char *text);

/* ============================================================================
 * Virtual memory (ADR 0010, A1)
 *
 * Reserving claims a range of addresses and costs no RAM; committing backs
 * pages of a reserved range with memory, zero-filled on first touch. Touching
 * a reserved page that is not committed crashes, which is what catches
 * overruns. Sizes and pointers are whole pages (RB_ASSERT): rounding is the
 * caller's job, so it knows exactly what it got.
 * ========================================================================== */

/* Bytes per page: the unit of commit and decommit. A power of two, 4 KiB on x64. */
usize rb_platform_page_size(void);

/*
 * Alignment of every reservation's start: 64 KiB on Windows, the page size on
 * Linux. A multiple of the page size.
 */
usize rb_platform_reserve_granularity(void);

/* `size` > 0, whole pages. NULL on failure (logged): no address range that large is free. */
void *rb_platform_memory_reserve(usize size);

/*
 * Pages of a reserved range become readable and writable. Committing pages
 * already committed keeps their contents. False on failure (logged): the system
 * is out of memory (RAM plus page file / swap).
 */
bool rb_platform_memory_commit(void *ptr, usize size);

/* Gives the pages' memory back; they stay reserved and read as zero once committed again. */
void rb_platform_memory_decommit(void *ptr, usize size);

/* `ptr` and `size` exactly as reserved: the whole range is freed, committed or not. */
void rb_platform_memory_release(void *ptr, usize size);

/* ============================================================================
 * Aligned heap (ADR 0010, J1)
 *
 * The C runtime's heap with any power-of-two alignment: _aligned_malloc on
 * Windows (the UCRT lacks C11 aligned_alloc, as its aligned blocks cannot be
 * freed with plain free()), posix_memalign on Linux. Sizes are > 0: what
 * malloc does with 0 differs between runtimes. Failures are not logged here:
 * the allocator knows what was asked.
 * ========================================================================== */

/* NULL when the heap has no memory left. */
void *rb_platform_heap_alloc(usize size, usize align);

/*
 * Keeps the first min(old, new) bytes, may move. `align` as allocated. NULL on
 * failure, the old block still valid.
 */
void *rb_platform_heap_resize(void *ptr, usize old_size, usize new_size, usize align);

/* A block from rb_platform_heap_alloc or _resize, never NULL. */
void rb_platform_heap_free(void *ptr);

/* ============================================================================
 * Dynamic libraries (ADR 0013)
 *
 * Loading a DLL / shared object while running, instead of linking it: a
 * missing library is then an error the engine reports, not an executable the
 * OS refuses to start. Implemented by win32/win32_library.c and
 * linux/linux_library.c.
 * ========================================================================== */

/* Opaque: an HMODULE on Windows, a dlopen handle on Linux. */
typedef struct rb_platform_library rb_platform_library;

/*
 * Any function's address. Cast it to the real type before calling: calling
 * through a different type is undefined behaviour.
 */
typedef void (*rb_platform_proc)(void);

/*
 * `name` is a file name (UTF-8), searched where the OS looks for libraries;
 * Windows skips the current folder and PATH. NULL on failure (logged).
 */
rb_platform_library *rb_platform_library_open(const char *name);

/* NULL when the library does not export `name`; not logged, absence may be expected. */
rb_platform_proc rb_platform_library_symbol(rb_platform_library *library, const char *name);

/* Every symbol taken from `library` becomes invalid. */
void rb_platform_library_close(rb_platform_library *library);

/* ============================================================================
 * Files and paths (ADR 0032)
 *
 * Paths are UTF-8. On Windows they go to the -W functions as UTF-16, and the
 * paths the OS returns come back with '/' instead of '\'; Linux takes and
 * gives the bytes as they are. Implemented by win32/win32_file.c and
 * linux/linux_file.c. Failures to open, replace or remove are not logged here
 * (the caller knows what the file is for): errno says why, EILSEQ for a path
 * that is not UTF-8, ENAMETOOLONG for one longer than RB_FILE_PATH_MAX.
 * ========================================================================== */

/* fopen with a UTF-8 path. NULL on failure, errno set. */
FILE *rb_platform_file_open(const char *path, const char *mode);

/* The size of an open regular file. False for anything else (a pipe, a terminal). */
bool rb_platform_file_size(FILE *file, u64 *size);

/*
 * What was written to `file` forced onto the disk (ADR 0046): stdio's buffer
 * to the OS, then the OS's cache to the disk. Returns when the disk has it.
 * False on failure, errno set.
 */
bool rb_platform_file_sync(FILE *file);

/*
 * `to` replaced by `from` in one step: whoever opens `to` finds the old file
 * or the new one, never neither. `to` need not exist. Both on the same
 * volume. The move itself is forced to the disk where the file system allows
 * it (ADR 0046): one that refuses is logged at debug, not a failure. On Windows
 * it waits a moment for another program to let go of the files. False on
 * failure, errno set, both files as they were.
 */
bool rb_platform_file_replace(const char *from, const char *to);

/* False on failure, errno set (ENOENT: there was no such file). */
bool rb_platform_file_remove(const char *path);

/*
 * The folder `path`, created if missing; its parent must exist. 0700 on Linux,
 * as XDG asks for a user's data. True when it is a folder afterwards, created
 * now or before; false otherwise, errno set (EEXIST: a file has that name).
 */
bool rb_platform_dir_create(const char *path);

/*
 * The running executable's absolute path, '/'-separated, into `out`. Its
 * length, or 0 (logged) when the OS does not tell or it does not fit.
 */
usize rb_platform_executable_path(char *out, usize size);

/* The current directory, absolute, '/'-separated, as above. */
usize rb_platform_current_dir(char *out, usize size);

/*
 * The user's folder for the programs' data (ADR 0046), absolute,
 * '/'-separated, without a final '/': "C:/Users/<name>/AppData/Roaming" on
 * Windows; on Linux $XDG_DATA_HOME, or "<home>/.local/share". Its length, or
 * 0 (logged) when the OS does not tell or it does not fit.
 */
usize rb_platform_user_data_dir(char *out, usize size);

/*
 * The command line in UTF-8 (ADR 0032, E1). On Windows, when `argv` is the C
 * runtime's own (what main received, in the ANSI code page), the arguments are
 * split again from the UTF-16 command line into one block of the platform heap;
 * *utf8_argc may then differ from `argc`. Any other `argv`, and every `argv`
 * on Linux, comes back as it is; so does main's when the conversion fails
 * (logged, to stderr only: the logger has not started).
 */
char **rb_platform_args_utf8(int argc, char **argv, int *utf8_argc);

/* What rb_platform_args_utf8 returned, given its `argv`: freed if it was a new block. */
void rb_platform_args_free(char **argv, char **utf8_argv);

#endif /* RB_PLATFORM_OS_H */
