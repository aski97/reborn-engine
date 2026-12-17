/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Linux's audio backends, best first (ADR 0036, H2). A second backend (ALSA,
 * for systems without a sound server) is a file of its own and a line here;
 * the null one is added by the audio system.
 */
#include "audio/audio_backend.h"

extern const rb_audio_backend RB_AUDIO_BACKEND_PULSE;

static const rb_audio_backend *const LINUX_AUDIO_BACKENDS[] = {&RB_AUDIO_BACKEND_PULSE};

u32 rb_audio_platform_backends(const rb_audio_backend *const **out) {
    *out = LINUX_AUDIO_BACKENDS;
    return (u32)RB_ARRAY_COUNT(LINUX_AUDIO_BACKENDS);
}
