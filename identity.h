#pragma once
#include <windows.h>
#include <bcrypt.h>
#include <stdio.h>
#include <string.h>

constexpr char steam[] = "91f52120b53cfa789d63b26ed68cd2dbf3f8ac8ad825f4ddf7d730efa8779b43";
constexpr char steamLaa[] = "0d0bff0be350dfb47f233d63d2271bc0fcc33d3107bf94df86c90a8b6cd29337";
inline bool supported(const char* hash) {
    return !strcmp(hash, steam) || !strcmp(hash, steamLaa);
}

inline bool fingerprint(const wchar_t* path, char (&out)[65]) {
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    bool ok = BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0 &&
              BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) >= 0;
    BYTE buffer[4096], digest[32];
    DWORD bytes;
    while (ok) {
        ok = ReadFile(file, buffer, sizeof(buffer), &bytes, nullptr) != 0;
        if (!ok || !bytes) break;
        ok = BCryptHashData(hash, buffer, bytes, 0) >= 0;
    }
    if (ok) ok = BCryptFinishHash(hash, digest, sizeof(digest), 0) >= 0;
    if (hash) BCryptDestroyHash(hash);
    if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
    CloseHandle(file);
    if (ok) {
        for (int i = 0; i < 32; ++i) sprintf(out + i * 2, "%02x", unsigned(digest[i]));
    }
    return ok;
}
