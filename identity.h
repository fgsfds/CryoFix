#pragma once
#include <windows.h>
#include <bcrypt.h>
#include <stdio.h>
#include <string.h>

// Windows returns an untyped function address. Keep the signature at the
// destination and use the same conversion for all dynamically loaded APIs.
template<class T>
inline T loadProc(HMODULE module, const char* name) {
    FARPROC address = GetProcAddress(module,name);
    T result;
    static_assert(sizeof result == sizeof address);
    memcpy(&result,&address,sizeof result);
    return result;
}

constexpr char steam[] = "91f52120b53cfa789d63b26ed68cd2dbf3f8ac8ad825f4ddf7d730efa8779b43";
constexpr char steamLaa[] = "0d0bff0be350dfb47f233d63d2271bc0fcc33d3107bf94df86c90a8b6cd29337";
constexpr char steamUnpacked[] = "fd29b35b26170c61b2f575bce1eaf66931800378e08dde6e729904362b3036db";
constexpr char steamUnpackedLaa[] = "d59423801c7a5d18f24b7ce0b8bc2401a7ad4ab63952205996364720ec3d856a";
constexpr char gog[] = "05020a0c4d0cb46639afba6715ac6bf51b7847fef68950eb85af368f7d66c905";
constexpr char gogLaa[] = "461998ec6c7691a28a02cba18cd279bc36c81e55b9c0c58eb150045045f88deb";

inline bool gameFilename(const wchar_t* name) {
    return !_wcsicmp(name,L"Cryostasis.exe") || !_wcsicmp(name,L"Cryostasis_laa.exe") ||
           !_wcsicmp(name,L"Cryostasis_gog.exe");
}

// Only known, unpatched inputs have an authorized output hash.
inline const char* laaTarget(const char* hash) {
    if (!strcmp(hash,gog)) return gogLaa;
    if (!strcmp(hash,steam) || !strcmp(hash,steamUnpacked)) return steamUnpackedLaa;
    return nullptr;
}

inline bool isGog(const char* hash) {
    return !strcmp(hash,gog) || !strcmp(hash,gogLaa);
}

inline bool supported(const char* hash) {
    return !strcmp(hash, steam) || !strcmp(hash, steamLaa) ||
           !strcmp(hash, steamUnpacked) || !strcmp(hash, steamUnpackedLaa) || isGog(hash);
}

inline bool digestBytes(const BYTE* data, size_t size, char (&out)[65]) {
    if (size > MAXDWORD) return false;
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BYTE digest[32];
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) return false;
    bool ok = BCryptHash(algorithm, nullptr, 0, const_cast<BYTE*>(data), ULONG(size), digest, sizeof digest) >= 0;
    BCryptCloseAlgorithmProvider(algorithm, 0);
    if (ok) for (int i = 0; i < 32; ++i) sprintf(out+i*2, "%02x", unsigned(digest[i]));
    return ok;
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
