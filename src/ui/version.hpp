#pragma once
#include <winver.h>

// Read the executable once, before starting the trading worker.
inline std::string readAppVersion(const wchar_t *exe) {
    DWORD unused = 0;
    DWORD size = GetFileVersionInfoSizeW(exe, &unused);
    std::vector<BYTE> data(size);
    void *root = nullptr;
    UINT length = 0;
    if (!size || !GetFileVersionInfoW(exe, 0, size, data.data()) ||
        !VerQueryValueW(data.data(), L"\\", &root, &length) || length < sizeof(VS_FIXEDFILEINFO))
        return "unknown";
    const auto &info = *static_cast<const VS_FIXEDFILEINFO *>(root);
    if (info.dwSignature != VS_FFI_SIGNATURE)
        return "unknown";
    return std::to_string(HIWORD(info.dwFileVersionMS)) + "." +
           std::to_string(LOWORD(info.dwFileVersionMS)) + "." +
           std::to_string(HIWORD(info.dwFileVersionLS));
}
