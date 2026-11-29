/*
 * The audio system's engine-side entry points (ADR 0036): the app starts it,
 * feeds it once a frame and stops it; tests start it with backends of their own.
 */
#ifndef RB_AUDIO_INTERNAL_H
#define RB_AUDIO_INTERNAL_H

#include <reborn/audio.h>
#include <reborn/clock.h>
#include <reborn/memory.h>

#include "audio/audio_backend.h"

/* How long a lost device waits between two attempts to open a real one again (G2). */
#define AUDIO_RETRY_NS_DEFAULT (2u * RB_NS_PER_S)

/* What the app never changes and tests do. Fields added later default to zero. */
typedef struct audio_startup_desc {
    /* NULL: the platform's (audio_platform_backends). The null backend is always added last. */
    const audio_backend *const *backends;
    u32                         backend_count;
    u64                         retry_ns; /* 0: AUDIO_RETRY_NS_DEFAULT */
} audio_startup_desc;

/*
 * Values may one day come from a file: logged and refused, not asserted. The
 * backend's name is checked against the platform's list and "null".
 */
bool rb_audio_config_validate(const rb_audio_config *config);

/*
 * Starts the audio thread, which opens the first backend that works (the
 * null one at worst): returns before the device is open. NULL on failure
 * (logged): out of memory, the thread refused, a backend name not in the list.
 * `desc` may be NULL.
 */
rb_audio *rb_audio_startup(rb_allocator allocator, const rb_audio_config *config,
                           const audio_startup_desc *desc);

/* Once a frame: what the audio thread reported (a device opened, a device lost). */
void rb_audio_update(rb_audio *audio);

/* Stops the thread, which closes its device, and frees everything. NULL does nothing. */
void rb_audio_shutdown(rb_audio *audio);

#endif /* RB_AUDIO_INTERNAL_H */
