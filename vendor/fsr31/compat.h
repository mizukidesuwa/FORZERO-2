#pragma once

// Private forced include for the SDK's Windows CRT calls on mobile.
#include <bit>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <iterator>
#include <locale>

#define _countof std::size
#define sprintf_s snprintf
#define swprintf_s swprintf

inline int wcscpy_s(wchar_t* dst, size_t n, const wchar_t* src) {
    if (!n) return EINVAL;
    size_t len = wcslen(src);
    if (len >= n) {
        dst[0] = 0;
        return ERANGE;
    }
    std::wmemcpy(dst, src, len + 1);
    return 0;
}

template<size_t N>
inline int wcscpy_s(wchar_t (&dst)[N], const wchar_t* src) {
    return wcscpy_s(dst, N, src);
}

inline int strcpy_s(char* dst, size_t n, const char* src) {
    if (!n) return EINVAL;
    size_t len = strlen(src);
    if (len >= n) {
        dst[0] = 0;
        return ERANGE;
    }
    memcpy(dst, src, len + 1);
    return 0;
}

#include <FidelityFX/host/ffx_util.h>
#include <FidelityFX/host/ffx_types.h>
// 32-bit wchar_t grows internal shader labels. Keep the SDK's static size check.
#undef FFX_SDK_DEFAULT_CONTEXT_SIZE
#define FFX_SDK_DEFAULT_CONTEXT_SIZE (1024 * 256)
