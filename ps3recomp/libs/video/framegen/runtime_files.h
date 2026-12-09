#pragma once
#include <bcrypt.h>
#include <array>
#include <cstdio>
#include <string>
namespace temporal {
// These are the production redistributables in the pinned SDKs. Check the entire
// plugin set before the interposer can load dependent DLLs from the package.
inline bool matchesRuntime(const std::wstring &dir, const wchar_t *name, const char *expected) {
    const auto path = dir + L"\\" + name;
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    bool ok = BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0 &&
              BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) >= 0;
    std::array<UCHAR, 32768> buffer;
    while (ok) {
        DWORD used = 0;
        ok = ReadFile(file, buffer.data(), static_cast<DWORD>(buffer.size()), &used, nullptr) != 0;
        if (!ok || !used)
            break;
        ok = BCryptHashData(hash, buffer.data(), used, 0) >= 0;
    }
    UCHAR digest[32]{};
    if (ok)
        ok = BCryptFinishHash(hash, digest, sizeof(digest), 0) >= 0;
    if (hash)
        BCryptDestroyHash(hash);
    if (alg)
        BCryptCloseAlgorithmProvider(alg, 0);
    CloseHandle(file);
    static const char hex[] = "0123456789abcdef";
    for (int i = 0; ok && i < 32; ++i)
        ok = hex[digest[i] >> 4] == expected[2 * i] && hex[digest[i] & 15] == expected[2 * i + 1];
    if (!ok)
        fprintf(stderr, "[framegen] unexpected or unreadable runtime: %ls\n", name);
    return ok;
}
inline bool verifyRuntime(const std::wstring &dir, bool amd) {
    if (amd)
        return matchesRuntime(dir, L"amd_fidelityfx_framegeneration_dx12.dll",
                              "e6843252f58b0341a0d80f6a20bc0d840643ee95bc48c22cac08745344577bb6");
    struct File {
        const wchar_t *name;
        const char *hash;
    };
    static const File files[] = {
        {L"sl.interposer.dll", "b1d7395aebd7b9722841d64dcf7433680020b6a8e421f851c16d5ba0c2182edf"},
        {L"sl.common.dll", "38eea3b4209afc455636ea372b5933d65fcc13becec6c84d101dcfc4d8648f75"},
        {L"sl.reflex.dll", "443577e869352436ff7ec8f4d9c90418d3e95368436ce219261e0f4f07a38122"},
        {L"sl.pcl.dll", "5698c38e722318681f215c9fe68e45b9bedd51378acc699d8eee26e961e57770"},
        {L"sl.dlss_g.dll", "3ed9538df724993bea8a050195a6a78b9c8c8a566d5b05ade477aab3c390e90f"},
        {L"nvngx_dlssg.dll", "8d59d49b36410dd6b62fef2503a5871d347415bd85d943fa0848563a95dd50c7"}};
    for (const auto &f : files)
        if (!matchesRuntime(dir, f.name, f.hash))
            return false;
    return true;
}
} // namespace temporal
