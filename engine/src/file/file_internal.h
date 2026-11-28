/*
 * Files (ADR 0032): the part of the reader the tests drive directly.
 */
#ifndef RB_FILE_INTERNAL_H
#define RB_FILE_INTERNAL_H

#include <reborn/file.h>

#include <stdio.h>

/* What every rb_file_data's bytes are aligned to. */
#define RB_FILE_DATA_ALIGN 16u

/* A file without a size (a pipe) is read into a buffer that doubles from this. */
#define RB_FILE_CHUNK_MIN RB_KIB(64)

/*
 * Everything after the open: `file` read to its end into `*out`. `size` is the
 * file's size when the OS told it, NULL otherwise; `name` is for the log.
 * `desc` has its defaults filled in.
 */
bool rb_file_read_stream(FILE *file, const char *name, const u64 *size,
                         const rb_file_read_desc *desc, rb_file_data *out);

#endif /* RB_FILE_INTERNAL_H */
