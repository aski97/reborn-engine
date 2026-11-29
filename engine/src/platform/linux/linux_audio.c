/*
 * Linux's audio backends, best first (ADR 0036, H2). A second backend (ALSA,
 * for systems without a sound server) is a file of its own and a line here;
 * the null one is added by the audio system.
 */
#include "audio/audio_backend.h"

extern const audio_backend pulse_audio_backend;

static const audio_backend *const linux_audio_backends[] = {&pulse_audio_backend};

u32 audio_platform_backends(const audio_backend *const **out) {
    *out = linux_audio_backends;
    return (u32)RB_ARRAY_COUNT(linux_audio_backends);
}
