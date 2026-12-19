/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The version: what the library answers against the header's macros. */
#include "rb_test.h"

#include <stdio.h>

#include <reborn/core/version.h>

/* The header describes what we compiled against, the functions what we linked. */
RB_TEST(version, string_matches_header) {
    RB_EXPECT_EQ_STR(rb_version_string(), RB_VERSION_STRING);
}

RB_TEST(version, number_matches_header) {
    RB_EXPECT_EQ_UINT(rb_version_number(), RB_VERSION_NUMBER);
}

/* As Vulkan packs its versions: 12 bits of patch, 10 of minor, the major above them. */
RB_TEST(version, number_unpacks_to_components) {
    u32 number = rb_version_number();
    RB_EXPECT_EQ_UINT(number >> 22, RB_VERSION_MAJOR);
    RB_EXPECT_EQ_UINT((number >> 12) & 0x3FFu, RB_VERSION_MINOR);
    RB_EXPECT_EQ_UINT(number & 0xFFFu, RB_VERSION_PATCH);
}

RB_TEST(version, string_matches_components) {
    char expected[32];
    snprintf(expected, sizeof expected, "%d.%d.%d", RB_VERSION_MAJOR, RB_VERSION_MINOR,
             RB_VERSION_PATCH);
    RB_EXPECT_EQ_STR(rb_version_string(), expected);
}
