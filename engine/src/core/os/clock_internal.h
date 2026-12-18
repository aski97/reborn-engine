/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * A counter's ticks to nanoseconds, for the Win32 clock and for the tests,
 * which feed it values no real clock reaches in a test run.
 */
#ifndef RB_CORE_OS_CLOCK_INTERNAL_H
#define RB_CORE_OS_CLOCK_INTERNAL_H

#include <reborn/core/defines.h>

/*
 * Converts a counter reading to nanoseconds, rounding down. `frequency` is in
 * ticks per second and must not be 0. Exact for frequencies up to 18 GHz and
 * results up to 584 years: no intermediate product overflows.
 */
u64 rb_time_ticks_to_ns(u64 ticks, u64 frequency);

#endif /* RB_CORE_OS_CLOCK_INTERNAL_H */
