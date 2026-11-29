/*
 * Windows' audio backends, best first (ADR 0036, H2). A second backend is a
 * file of its own and a line here; the null one is added by the audio system.
 */
#include "audio/audio_backend.h"

extern const audio_backend wasapi_audio_backend;

static const audio_backend *const win32_audio_backends[] = {&wasapi_audio_backend};

u32 audio_platform_backends(const audio_backend *const **out) {
    *out = win32_audio_backends;
    return (u32)RB_ARRAY_COUNT(win32_audio_backends);
}
