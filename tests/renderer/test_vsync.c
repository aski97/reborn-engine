/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Vsync's names (ADR 0039): what logs, commands and the sandbox show. */
#include "rb_test.h"

#include <reborn/renderer/renderer.h>

RB_TEST(vsync, every_value_has_a_name) {
    RB_EXPECT_EQ_STR(rb_vsync_name(RB_VSYNC_ON), "on");
    RB_EXPECT_EQ_STR(rb_vsync_name(RB_VSYNC_OFF), "off");
    RB_EXPECT_EQ_STR(rb_vsync_name(RB_VSYNC_COUNT), "unknown");
}
