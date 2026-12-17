/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Name hashes (ADR 0038): FNV-1a 64, frozen by its published test vectors. */
#include "rb_test.h"

#include <reborn/core/hash.h>

/*
 * From the FNV authors' test suite. A change here means every hash stored in
 * a file is wrong: it needs a new ADR, not a new expected value.
 */
RB_TEST(hash, matches_the_published_fnv1a_64_vectors) {
    RB_EXPECT_EQ_UINT(rb_hash_bytes(NULL, 0), 0xcbf29ce484222325ull);
    RB_EXPECT_EQ_UINT(rb_hash_bytes("a", 1), 0xaf63dc4c8601ec8cull);
    RB_EXPECT_EQ_UINT(rb_hash_bytes("foobar", 6), 0x85944171f73967e8ull);
    RB_EXPECT_EQ_UINT(rb_hash_bytes("chongo was here!\n", 17), 0x46810940eff5f915ull);
}

/*
 * A C string hashes as its bytes; those above 127 enter as themselves: a
 * signed char would sign-extend them into other hashes.
 */
RB_TEST(hash, utf8_text_hashes_its_bytes) {
    RB_EXPECT_EQ_UINT(rb_hash_cstr("citt\xC3\xA0"), 0xf91f4ba181e4f312ull);
}

/* The bytes, not the text up to a NUL: data that is not text hashes whole. */
RB_TEST(hash, bytes_after_a_nul_count) {
    RB_EXPECT(rb_hash_bytes("a\0b", 3) != rb_hash_bytes("a", 1));
}
