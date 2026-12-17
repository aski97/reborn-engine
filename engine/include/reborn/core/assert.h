/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Assertions: checks of conditions that can only be false because of a bug in
 * the code, never because of input or the environment.
 *
 *   RB_ASSERT(index < count);
 *   RB_ASSERT_MSG(window.id != 0, "window %u was never created", slot);
 *
 * On failure: a FATAL log with the condition's text, a breakpoint if a debugger
 * is attached, then abort(). Disabled in release: the condition is NOT
 * evaluated there, so it must have no side effects.
 */
#ifndef RB_CORE_ASSERT_H
#define RB_CORE_ASSERT_H

#include <reborn/core/log.h>

/* Define it (0 or 1) before including this header to override the default. */
#ifndef RB_ASSERT_ENABLED
    #if defined(RB_DEBUG)
        #define RB_ASSERT_ENABLED 1
    #else
        #define RB_ASSERT_ENABLED 0
    #endif
#endif

/** Called by the macros below, not directly. */
RB_API _Noreturn void rb_assert_fail(const char *expr, const char *file, u32 line,
                                     const char *func);
RB_API _Noreturn void rb_assert_fail_msg(const char *expr, const char *file, u32 line,
                                         const char *func, const char *fmt, ...)
    RB_PRINTF_FORMAT(5, 6);

/**
 * Stops the program when `cond` is false. In release `cond` still has to
 * compile, so a broken assert is noticed there too, but it is never evaluated.
 */
#define RB_ASSERT(cond)                                                                            \
    do {                                                                                           \
        if (RB_ASSERT_ENABLED && !(cond)) {                                                        \
            rb_assert_fail(#cond, __FILE__, __LINE__, __func__);                                   \
        }                                                                                          \
    } while (0)

/** As RB_ASSERT, with a printf-style message: the values that explain the failure. */
#define RB_ASSERT_MSG(cond, ...)                                                                   \
    do {                                                                                           \
        if (RB_ASSERT_ENABLED && !(cond)) {                                                        \
            rb_assert_fail_msg(#cond, __FILE__, __LINE__, __func__, __VA_ARGS__);                  \
        }                                                                                          \
    } while (0)

#endif /* RB_CORE_ASSERT_H */
