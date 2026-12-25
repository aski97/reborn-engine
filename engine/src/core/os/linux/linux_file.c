/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Files and paths, Linux. The kernel takes a path as bytes, UTF-8 by
 * convention: C's stdio is enough, nothing is converted.
 */

/*
 * fileno, fsync, readlink, getcwd and getpwuid_r are POSIX, not C17 (see
 * linux_console.c); renameat2 is Linux's own.
 */
#define _GNU_SOURCE

#include "core/os/os_file.h"

#include <reborn/core/assert.h>
#include <reborn/core/file.h>
#include <reborn/core/log.h>

#include <errno.h>
#include <fcntl.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* ============================================================================
 * Files
 * ========================================================================== */

FILE *rb_os_file_open(const char *path, const char *mode) {
    RB_ASSERT(path != NULL && mode != NULL);
    /* The same limit as on Windows: a path that works here works there. */
    if (strlen(path) >= RB_FILE_PATH_MAX) {
        errno = ENAMETOOLONG;
        return NULL;
    }
    return fopen(path, mode);
}

bool rb_os_file_get_size(FILE *file, u64 *size) {
    RB_ASSERT(file != NULL && size != NULL);
    struct stat info;
    if (fstat(fileno(file), &info) != 0 || !S_ISREG(info.st_mode)) {
        return false;
    }
    *size = (u64)info.st_size;
    return true;
}

bool rb_os_file_sync(FILE *file) {
    RB_ASSERT(file != NULL);
    return fflush(file) == 0 && fsync(fileno(file)) == 0;
}

/*
 * A rename is a change of the folder: until the folder reaches the disk, a
 * power cut may bring back the old name. A file system may refuse to flush a
 * folder: the file's bytes are on the disk already, so that is logged at debug,
 * not a failure.
 */
static void linux_sync_parent(const char *path) {
    char        folder[RB_FILE_PATH_MAX];
    const char *slash = strrchr(path, '/');
    if (slash == NULL) {
        memcpy(folder, ".", 2);
    } else {
        /* "/x": the folder is the system's root. */
        usize length = slash == path ? 1 : (usize)(slash - path);
        memcpy(folder, path, length);
        folder[length] = '\0';
    }
    int descriptor = open(folder, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (descriptor < 0) {
        RB_LOG_DEBUG("Folder \"%s\": cannot open it to flush it (%s)", folder, strerror(errno));
        return;
    }
    if (fsync(descriptor) != 0) {
        RB_LOG_DEBUG("Folder \"%s\": cannot flush it (%s)", folder, strerror(errno));
    }
    close(descriptor);
}

/* POSIX rename replaces an existing `to` atomically: the guarantee save files rely on. */
bool rb_os_file_replace(const char *from, const char *to) {
    RB_ASSERT(from != NULL && to != NULL);
    /* The same limit as on Windows, and linux_sync_parent's buffer. */
    if (strlen(to) >= RB_FILE_PATH_MAX) {
        errno = ENAMETOOLONG;
        return false;
    }
    if (rename(from, to) != 0) {
        return false;
    }
    linux_sync_parent(to);
    return true;
}

/*
 * link gives the file a second name, never a taken one, for the file systems
 * that cannot rename that way (NFS, a Windows folder seen from WSL). Two steps:
 * there, two programs moving the same file at the same instant can still clash.
 */
bool rb_os_file_move(const char *from, const char *to) {
    RB_ASSERT(from != NULL && to != NULL);
    if (renameat2(AT_FDCWD, from, AT_FDCWD, to, RENAME_NOREPLACE) == 0) {
        return true;
    }
    return errno == EINVAL && link(from, to) == 0 && unlink(from) == 0;
}

bool rb_os_file_remove(const char *path) {
    RB_ASSERT(path != NULL);
    /* Not C's remove, which takes away an empty folder too: Windows refuses it. */
    return unlink(path) == 0;
}

bool rb_os_dir_create(const char *path) {
    RB_ASSERT(path != NULL);
    /* The same limit as on Windows: a path that works here works there. */
    if (strlen(path) >= RB_FILE_PATH_MAX) {
        errno = ENAMETOOLONG;
        return false;
    }
    if (mkdir(path, 0700) == 0) {
        return true;
    }
    if (errno != EEXIST) {
        return false;
    }
    /* A file of that name exists too: only a folder will do. */
    struct stat info;
    if (stat(path, &info) == 0 && S_ISDIR(info.st_mode)) {
        return true;
    }
    errno = EEXIST;
    return false;
}

/* ============================================================================
 * Paths
 * ========================================================================== */

usize rb_os_get_executable_path(char *out, usize size) {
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

usize rb_os_get_current_dir(char *out, usize size) {
    RB_ASSERT(out != NULL && size > 0);
    if (getcwd(out, size) == NULL) {
        RB_LOG_ERROR("Current directory: getcwd failed (%s)", strerror(errno));
        out[0] = '\0';
        return 0;
    }
    return strlen(out);
}

/*
 * `base` (absolute, its final '/'s dropped) followed by `suffix` into `out`.
 * The length, or 0 when it does not fit.
 */
static usize linux_join(const char *base, const char *suffix, char *out, usize size) {
    usize length = strlen(base);
    while (length > 1 && base[length - 1] == '/') {
        --length;
    }
    int written = snprintf(out, size, "%.*s%s", (int)length, base, suffix);
    if (written < 0 || (usize)written >= size) {
        out[0] = '\0';
        return 0;
    }
    return (usize)written;
}

/*
 * The XDG Base Directory spec: $XDG_DATA_HOME when set and absolute (a
 * relative one is to be ignored), else $HOME/.local/share. $HOME is missing
 * in some service environments: the user database knows the home then.
 */
usize rb_os_get_user_data_dir(char *out, usize size) {
    RB_ASSERT(out != NULL && size > 0);
    out[0] = '\0';
    const char *xdg = getenv("XDG_DATA_HOME");
    if (xdg != NULL && xdg[0] == '/') {
        usize length = linux_join(xdg, "", out, size);
        if (length == 0) {
            RB_LOG_ERROR("User data folder: $XDG_DATA_HOME is longer than %zu bytes", size - 1);
        }
        return length;
    }
    const char *home = getenv("HOME");
    /* getpwuid_r's strings live here: the home path among them, used below. */
    char record[4096];
    if (home == NULL || home[0] != '/') {
        struct passwd  entry;
        struct passwd *found = NULL;
        int            error = getpwuid_r(getuid(), &entry, record, sizeof(record), &found);
        if (error != 0 || found == NULL || found->pw_dir == NULL || found->pw_dir[0] != '/') {
            RB_LOG_ERROR("User data folder: no $HOME, and the user database has no home (%s)",
                         error != 0 ? strerror(error) : "no entry");
            return 0;
        }
        home = found->pw_dir;
    }
    usize length = linux_join(home, "/.local/share", out, size);
    if (length == 0) {
        RB_LOG_ERROR("User data folder: the home \"%s\" is too long", home);
    }
    return length;
}

/* ============================================================================
 * Command line
 * ========================================================================== */

/* The arguments are the bytes the shell passed: UTF-8 already. */
char **rb_os_args_utf8(int argc, char **argv, int *utf8_argc) {
    RB_ASSERT(utf8_argc != NULL);
    *utf8_argc = argc;
    return argv;
}

void rb_os_args_free(char **argv, char **utf8_argv) {
    RB_UNUSED(argv);
    RB_UNUSED(utf8_argv);
}
