/*
 * Vsync's names (ADR 0039): the same on every backend.
 */
#include <reborn/renderer/renderer.h>

const char *rb_vsync_name(rb_vsync vsync) {
    switch (vsync) {
    case RB_VSYNC_ON:
        return "on";
    case RB_VSYNC_OFF:
        return "off";
    case RB_VSYNC_COUNT:
        break;
    }
    return "unknown";
}
