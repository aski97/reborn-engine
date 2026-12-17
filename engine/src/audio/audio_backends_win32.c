/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Windows' audio backends, best first (ADR 0036, H2). A second backend is a
 * file of its own and a line here; the null one is added by the audio system.
 */
#include "audio/audio_backend.h"

extern const rb_audio_backend RB_AUDIO_BACKEND_WASAPI;

static const rb_audio_backend *const WIN32_AUDIO_BACKENDS[] = {&RB_AUDIO_BACKEND_WASAPI};

u32 rb_audio_platform_backends(const rb_audio_backend *const **out) {
    *out = WIN32_AUDIO_BACKENDS;
    return (u32)RB_ARRAY_COUNT(WIN32_AUDIO_BACKENDS);
}
