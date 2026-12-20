/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The WASAPI backend: the default output device in shared mode, driven by its
 * event. Windows mixes every program's sound itself; shared mode hands it our
 * stream, and AUTOCONVERTPCM has it convert our format (stereo float at 48 kHz)
 * to the device's.
 *
 * WASAPI is COM: objects are pointers to a table of functions (`lpVtbl`), each
 * taking the object first, as `this`. Every object we get must be released.
 * COM is initialized on the audio thread, which makes every call here.
 */
#include "audio/audio_backend.h"
#include "core/os/win32/win32_utf8.h"
#include "core/utf8.h"

#include <reborn/core/log.h>

#include <string.h>

#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>

#include <audioclient.h>
#include <mmdeviceapi.h>
#include <mmreg.h>

/*
 * The identifiers of the classes and interfaces we ask for, as the SDK's
 * headers give them. Defined here, so the engine does not link uuid.lib for six
 * constants.
 */
static const CLSID WASAPI_CLSID_DEVICE_ENUMERATOR = {
    0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}};
static const IID WASAPI_IID_DEVICE_ENUMERATOR = {
    0xA95664D2, 0x9614, 0x4F35, {0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6}};
static const IID WASAPI_IID_AUDIO_CLIENT = {
    0x1CB9AD4C, 0xDBFA, 0x4C32, {0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2}};
static const IID WASAPI_IID_RENDER_CLIENT = {
    0xF294ACFC, 0x3146, 0x4483, {0xA7, 0xBF, 0xAD, 0xDC, 0xA7, 0xC2, 0x60, 0xE2}};
static const GUID WASAPI_SUBTYPE_FLOAT = {
    0x00000003, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71}};
static const PROPERTYKEY WASAPI_KEY_FRIENDLY_NAME = {
    {0xA45C254E, 0xDF1C, 0x4EFD, {0x80, 0x20, 0x67, 0xD1, 0x46, 0xA8, 0x50, 0xE0}}, 14};

/* REFERENCE_TIME counts 100-nanosecond units. */
#define WASAPI_UNITS_PER_SECOND 10000000

/* wait's longest sleep: the thread must notice a quit, and a device that stops signaling. */
#define WASAPI_WAIT_MS 100u

typedef struct wasapi_state {
    bool                 com; /* CoInitializeEx succeeded: CoUninitialize at close */
    IMMDeviceEnumerator *enumerator;
    IMMDevice           *device;
    IAudioClient        *client;
    IAudioRenderClient  *render;
    HANDLE               event; /* signaled by the device every period */
    UINT32               buffer_frames;
    u32                  channels;
} wasapi_state;

/* ============================================================================
 * Errors
 * ========================================================================== */

/*
 * The HRESULTs we meet in practice, in words; the code alone for the rest. Not a
 * switch: some SDKs define E_NOTFOUND through an inline function, not a constant.
 */
static const char *wasapi_error_text(HRESULT hr) {
    if (hr == AUDCLNT_E_DEVICE_INVALIDATED) {
        return ": the device is gone";
    }
    if (hr == AUDCLNT_E_SERVICE_NOT_RUNNING) {
        return ": the audio service is not running";
    }
    if (hr == AUDCLNT_E_UNSUPPORTED_FORMAT) {
        return ": the format is not supported";
    }
    if (hr == AUDCLNT_E_DEVICE_IN_USE) {
        return ": the device is in exclusive use";
    }
    if (hr == E_NOTFOUND) {
        return ": no output device";
    }
    return "";
}

static void wasapi_log(HRESULT hr, const char *what) {
    RB_LOG_ERROR("WASAPI: %s failed (HRESULT 0x%08lX%s)", what, (unsigned long)hr,
                 wasapi_error_text(hr));
}

/* ============================================================================
 * Open and close
 * ========================================================================== */

/* Releases whatever open got so far, in reverse order. */
static void wasapi_release(wasapi_state *s) {
    if (s->render != NULL) {
        s->render->lpVtbl->Release(s->render);
    }
    if (s->client != NULL) {
        s->client->lpVtbl->Release(s->client);
    }
    if (s->device != NULL) {
        s->device->lpVtbl->Release(s->device);
    }
    if (s->enumerator != NULL) {
        s->enumerator->lpVtbl->Release(s->enumerator);
    }
    if (s->event != NULL) {
        CloseHandle(s->event);
    }
    if (s->com) {
        CoUninitialize();
    }
    *s = (wasapi_state){0};
}

/* "Speakers (Realtek Audio)": the name the system's sound settings show. Empty if unknown. */
static void wasapi_device_name(IMMDevice *device, char *out, usize size) {
    out[0] = '\0';
    IPropertyStore *store = NULL;
    if (FAILED(device->lpVtbl->OpenPropertyStore(device, STGM_READ, &store))) {
        return;
    }
    PROPVARIANT value;
    PropVariantInit(&value);
    if (SUCCEEDED(store->lpVtbl->GetValue(store, &WASAPI_KEY_FRIENDLY_NAME, &value)) &&
        value.vt == VT_LPWSTR) {
        char full[256];
        if (rb_win32_wide_to_utf8(value.pwszVal, full, (int)sizeof(full)) > 0) {
            rb_utf8_copy(out, size, rb_string_from_cstr(full));
        }
    }
    PropVariantClear(&value);
    store->lpVtbl->Release(store);
}

static REFERENCE_TIME wasapi_duration(u32 frames, u32 sample_rate) {
    return (REFERENCE_TIME)frames * WASAPI_UNITS_PER_SECOND / sample_rate;
}

/* Our format: interleaved 32-bit floats. The extensible form also names the speakers. */
static WAVEFORMATEXTENSIBLE wasapi_format(const rb_audio_open_desc *desc) {
    WAVEFORMATEXTENSIBLE format = {0};
    format.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
    format.Format.nChannels = (WORD)desc->channels;
    format.Format.nSamplesPerSec = desc->sample_rate;
    format.Format.wBitsPerSample = 32;
    format.Format.nBlockAlign = (WORD)(desc->channels * sizeof(f32));
    format.Format.nAvgBytesPerSec = desc->sample_rate * format.Format.nBlockAlign;
    format.Format.cbSize = sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX);
    format.Samples.wValidBitsPerSample = 32;
    format.dwChannelMask = SPEAKER_FRONT_LEFT | SPEAKER_FRONT_RIGHT;
    format.SubFormat = WASAPI_SUBTYPE_FLOAT;
    return format;
}

/* Every step that can fail, in order; `what` names the one that did. */
static HRESULT wasapi_start(wasapi_state *s, const rb_audio_open_desc *desc, const char **what) {
    *what = "CoCreateInstance(MMDeviceEnumerator)";
    HRESULT hr = CoCreateInstance(&WASAPI_CLSID_DEVICE_ENUMERATOR, NULL, CLSCTX_ALL,
                                  &WASAPI_IID_DEVICE_ENUMERATOR, (void **)&s->enumerator);
    if (FAILED(hr)) {
        return hr;
    }
    *what = "GetDefaultAudioEndpoint";
    hr = s->enumerator->lpVtbl->GetDefaultAudioEndpoint(s->enumerator, eRender, eConsole,
                                                        &s->device);
    if (FAILED(hr)) {
        return hr;
    }
    *what = "Activate(IAudioClient)";
    hr = s->device->lpVtbl->Activate(s->device, &WASAPI_IID_AUDIO_CLIENT, CLSCTX_ALL, NULL,
                                     (void **)&s->client);
    if (FAILED(hr)) {
        return hr;
    }
    /* The buffer is the latency asked for; the device's own period (10 ms) paces the event. */
    *what = "IAudioClient::Initialize";
    WAVEFORMATEXTENSIBLE format = wasapi_format(desc);
    DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM |
                  AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
    hr = s->client->lpVtbl->Initialize(s->client, AUDCLNT_SHAREMODE_SHARED, flags,
                                       wasapi_duration(desc->buffer_frames, desc->sample_rate), 0,
                                       (const WAVEFORMATEX *)&format, NULL);
    if (FAILED(hr)) {
        return hr;
    }
    *what = "CreateEvent";
    s->event = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (s->event == NULL) {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    *what = "IAudioClient::SetEventHandle";
    hr = s->client->lpVtbl->SetEventHandle(s->client, s->event);
    if (FAILED(hr)) {
        return hr;
    }
    *what = "IAudioClient::GetBufferSize";
    hr = s->client->lpVtbl->GetBufferSize(s->client, &s->buffer_frames);
    if (FAILED(hr)) {
        return hr;
    }
    *what = "GetService(IAudioRenderClient)";
    hr = s->client->lpVtbl->GetService(s->client, &WASAPI_IID_RENDER_CLIENT, (void **)&s->render);
    if (FAILED(hr)) {
        return hr;
    }
    /* Primed with a whole buffer of silence: the first event then asks for one period. */
    *what = "IAudioRenderClient::GetBuffer";
    BYTE *data = NULL;
    hr = s->render->lpVtbl->GetBuffer(s->render, s->buffer_frames, &data);
    if (FAILED(hr)) {
        return hr;
    }
    *what = "IAudioRenderClient::ReleaseBuffer";
    hr = s->render->lpVtbl->ReleaseBuffer(s->render, s->buffer_frames, AUDCLNT_BUFFERFLAGS_SILENT);
    if (FAILED(hr)) {
        return hr;
    }
    *what = "IAudioClient::Start";
    return s->client->lpVtbl->Start(s->client);
}

static bool wasapi_open(void *state, const rb_audio_open_desc *desc, rb_audio_device_info *info) {
    wasapi_state *s = state;
    s->channels = desc->channels;
    /* Multithreaded: the other mode needs a message loop, which this thread does not run. */
    HRESULT hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (SUCCEEDED(hr)) {
        s->com = true;
    } else if (hr != RPC_E_CHANGED_MODE) {
        if (!desc->retry) {
            wasapi_log(hr, "CoInitializeEx");
        }
        return false;
    }
    const char *what = "";
    hr = wasapi_start(s, desc, &what);
    if (FAILED(hr)) {
        if (!desc->retry) {
            wasapi_log(hr, what);
        }
        wasapi_release(s);
        return false;
    }
    info->buffer_frames = s->buffer_frames;
    wasapi_device_name(s->device, info->name, sizeof(info->name));
    return true;
}

static void wasapi_close(void *state) {
    wasapi_state *s = state;
    s->client->lpVtbl->Stop(s->client);
    wasapi_release(s);
}

/* ============================================================================
 * Wait and write
 * ========================================================================== */

/*
 * Woken by the device's event, or by the timeout: the padding is read either
 * way, and it is also where a vanished device shows up.
 */
static bool wasapi_wait(void *state, u32 *frames) {
    wasapi_state *s = state;
    if (WaitForSingleObject(s->event, WASAPI_WAIT_MS) == WAIT_FAILED) {
        wasapi_log(HRESULT_FROM_WIN32(GetLastError()), "WaitForSingleObject");
        return false;
    }
    UINT32  padding = 0;
    HRESULT hr = s->client->lpVtbl->GetCurrentPadding(s->client, &padding);
    if (FAILED(hr)) {
        wasapi_log(hr, "IAudioClient::GetCurrentPadding");
        return false;
    }
    *frames = s->buffer_frames - padding;
    return true;
}

static bool wasapi_write(void *state, const f32 *samples, u32 count) {
    wasapi_state *s = state;
    BYTE         *data = NULL;
    HRESULT       hr = s->render->lpVtbl->GetBuffer(s->render, count, &data);
    if (FAILED(hr)) {
        wasapi_log(hr, "IAudioRenderClient::GetBuffer");
        return false;
    }
    memcpy(data, samples, (usize)count * s->channels * sizeof(f32));
    hr = s->render->lpVtbl->ReleaseBuffer(s->render, count, 0);
    if (FAILED(hr)) {
        wasapi_log(hr, "IAudioRenderClient::ReleaseBuffer");
        return false;
    }
    return true;
}

const rb_audio_backend RB_AUDIO_BACKEND_WASAPI = {
    .name = RB_STRING("wasapi"),
    .state_size = sizeof(wasapi_state),
    .open = wasapi_open,
    .wait = wasapi_wait,
    .write = wasapi_write,
    .close = wasapi_close,
};
