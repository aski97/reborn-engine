/* Files and paths, Linux (ADR 0032): a path's bytes reach the kernel as they are. */
#include "rb_test.h"

#include <reborn/file.h>

#include <stdio.h>

#include "platform/platform_os.h"

RB_TEST(linux_file, a_utf8_name_is_the_same_bytes_on_disk) {
    const char *path = "test_linux_citt\xC3\xA0.txt";
    RB_REQUIRE(rb_file_write(path, "x", 1, NULL));
    /* Plain fopen, no conversion anywhere: the name on disk is these bytes. */
    FILE *file = fopen(path, "rb");
    RB_EXPECT(file != NULL);
    if (file != NULL) {
        fclose(file);
    }
    rb_platform_file_remove(path);
}
