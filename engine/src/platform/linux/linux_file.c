/*
 * Files and paths, Linux (ADR 0032). The kernel takes a path as bytes, UTF-8
 * by convention: C's stdio is enough, nothing is converted.
 */

/* fileno, readlink and getcwd are POSIX, not C17 (see linux_os.c). */
#define _POSIX_C_SOURCE 200809L

#include "platform/platform_os.h"

#include <reborn/assert.h>
#include <reborn/file.h>
#include <reborn/log.h>

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* ============================================================================
 * Files
 * ========================================================================== */

FILE *rb_platform_file_open(const char *path, const char *mode) {
    RB_ASSERT(path != NULL && mode != NULL);
    /* The same limit as on Windows: a path that works here works there. */
    if (strlen(path) >= RB_FILE_PATH_MAX) {
        errno = ENAMETOOLONG;
        return NULL;
    }
    return fopen(path, mode);
}

bool rb_platform_file_size(FILE *file, u64 *size) {
    RB_ASSERT(file != NULL && size != NULL);
    struct stat info;
    if (fstat(fileno(file), &info) != 0 || !S_ISREG(info.st_mode)) {
        return false;
    }
    *size = (u64)info.st_size;
    return true;
}

/* POSIX rename replaces an existing `to` atomically: the guarantee save files rely on. */
bool rb_platform_file_replace(const char *from, const char *to) {
    RB_ASSERT(from != NULL && to != NULL);
    return rename(from, to) == 0;
}

bool rb_platform_file_remove(const char *path) {
    RB_ASSERT(path != NULL);
    return remove(path) == 0;
}

/* ============================================================================
 * Paths
 * ========================================================================== */

usize rb_platform_executable_path(char *out, usize size) {
    RB_ASSERT(out != NULL && size > 0);
    /* A link the kernel keeps to the running executable; readlink adds no '\0'. */
    ssize_t length = readlink("/proc/self/exe", out, size - 1);
    if (length < 0) {
        RB_LOG_ERROR("Executable path: readlink(/proc/self/exe) failed (%s)", strerror(errno));
        out[0] = '\0';
        return 0;
    }
    /* A result that fills the buffer may have been cut: readlink does not say. */
    if ((usize)length >= size - 1) {
        RB_LOG_ERROR("Executable path: longer than %zu bytes", size - 2);
        out[0] = '\0';
        return 0;
    }
    out[length] = '\0';
    /*
     * The kernel appends " (deleted)" once the file is replaced while running:
     * a rebuild during a run. The folder and the name are still the ones wanted.
     */
    static const char deleted[] = " (deleted)";
    usize             suffix = sizeof(deleted) - 1;
    if ((usize)length > suffix && strcmp(out + length - suffix, deleted) == 0) {
        length -= (ssize_t)suffix;
        out[length] = '\0';
    }
    return (usize)length;
}

usize rb_platform_current_dir(char *out, usize size) {
    RB_ASSERT(out != NULL && size > 0);
    if (getcwd(out, size) == NULL) {
        RB_LOG_ERROR("Current directory: getcwd failed (%s)", strerror(errno));
        out[0] = '\0';
        return 0;
    }
    return strlen(out);
}

/* ============================================================================
 * Command line
 * ========================================================================== */

/* The arguments are the bytes the shell passed: UTF-8 already. */
char **rb_platform_args_utf8(int argc, char **argv, int *utf8_argc) {
    RB_ASSERT(utf8_argc != NULL);
    *utf8_argc = argc;
    return argv;
}

void rb_platform_args_free(char **argv, char **utf8_argv) {
    RB_UNUSED(argv);
    RB_UNUSED(utf8_argv);
}
