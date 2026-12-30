/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The user's languages, Windows. Two lists, as neither is enough: GetUserPreferredUILanguages has
 * the one Windows speaks and then its own fallback, usually English, which nobody chose; those
 * chosen in the settings, in their order, are only in the Windows Runtime.
 */
#include "core/os/os_language.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

#include "core/os/win32/win32_error.h"
#include "core/os/win32/win32_utf8.h"

#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#define COBJMACROS
#include <windows.h>

#include <roapi.h>
#include <windows.system.userprofile.h>
#include <winstring.h>

#include <string.h>
#include <wchar.h>

/* The SDK's names for C, too long to be read. */
typedef __x_ABI_CWindows_CSystem_CUserProfile_CIGlobalizationPreferencesStatics language_settings;
typedef __FIVectorView_1_HSTRING                                                language_list;
#define language_settings_get                                                                      \
    __x_ABI_CWindows_CSystem_CUserProfile_CIGlobalizationPreferencesStatics_get_Languages
#define language_settings_release                                                                  \
    __x_ABI_CWindows_CSystem_CUserProfile_CIGlobalizationPreferencesStatics_Release

/* Declared by the SDK's header, in none of its libraries. */
static const IID LANGUAGE_SETTINGS_IID = {
    0x01bf4326, 0xed37, 0x4e96, {0xb0, 0xe9, 0xc1, 0x34, 0x0d, 0x1e, 0xa1, 0x58}};

/* `name` after the `used` bytes of `out`: how many there are then. */
static usize language_append(const wchar_t *name, char *out, usize used, usize size) {
    char  utf8[LOCALE_NAME_MAX_LENGTH * 3];
    int   bytes = rb_win32_wide_to_utf8(name, utf8, (int)sizeof(utf8));
    usize length = bytes > 0 ? (usize)bytes - 1 : 0; /* without its terminator */
    usize colon = used > 0 ? 1 : 0;
    if (length == 0 || length + colon > size - used) {
        return used;
    }
    if (colon > 0) {
        out[used] = ':';
    }
    memcpy(out + used + colon, utf8, length);
    return used + colon + length;
}

/* The languages chosen in the settings, once the Windows Runtime is started on this thread. */
static HRESULT language_append_chosen(char *out, usize *used, usize size) {
    HSTRING_HEADER header;
    HSTRING        class_name = NULL;
    HRESULT        hr = WindowsCreateStringReference(
        RuntimeClass_Windows_System_UserProfile_GlobalizationPreferences,
        (UINT32)wcslen(RuntimeClass_Windows_System_UserProfile_GlobalizationPreferences), &header,
        &class_name);
    language_settings *settings = NULL;
    if (SUCCEEDED(hr)) {
        hr = RoGetActivationFactory(class_name, &LANGUAGE_SETTINGS_IID, (void **)&settings);
    }
    if (FAILED(hr)) {
        return hr;
    }
    language_list *list = NULL;
    UINT32         count = 0;
    hr = language_settings_get(settings, &list);
    if (SUCCEEDED(hr)) {
        hr = __FIVectorView_1_HSTRING_get_Size(list, &count);
    }
    for (UINT32 i = 0; i < count && SUCCEEDED(hr); ++i) {
        HSTRING name = NULL;
        hr = __FIVectorView_1_HSTRING_GetAt(list, i, &name);
        if (SUCCEEDED(hr)) {
            *used = language_append(WindowsGetStringRawBuffer(name, NULL), out, *used, size);
        }
        WindowsDeleteString(name);
    }
    if (list != NULL) {
        __FIVectorView_1_HSTRING_Release(list);
    }
    language_settings_release(settings);
    return hr;
}

usize rb_os_get_languages(char *out, usize size) {
    RB_ASSERT(out != NULL && size > 0);
    /* A name after the other, each with its terminator, and one more at the end. */
    wchar_t spoken[512] = {0};
    ULONG   count = 0;
    ULONG   length = (ULONG)RB_ARRAY_COUNT(spoken);
    if (!GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, spoken, &length)) {
        RB_WIN32_LOG_LAST_ERROR("GetUserPreferredUILanguages");
        spoken[0] = L'\0';
    }
    usize used = language_append(spoken, out, 0, size);
    /* S_FALSE too is to be undone; the other way of starting it, by who called, is as good. */
    HRESULT started = RoInitialize(RO_INIT_MULTITHREADED);
    HRESULT hr = language_append_chosen(out, &used, size);
    if (FAILED(hr)) {
        RB_LOG_WARN("The languages chosen in Windows' settings cannot be read: error 0x%08lx",
                    (unsigned long)hr);
    }
    if (SUCCEEDED(started)) {
        RoUninitialize();
    }
    for (const wchar_t *name = spoken; name[0] != L'\0'; name += wcslen(name) + 1) {
        used = language_append(name, out, used, size);
    }
    return used;
}
