#pragma once

#include "identity.h"
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include <string>

namespace laa {

constexpr uintptr_t STEAM_IMAGE_BASE = 0x400000;
constexpr wchar_t RESTART_ENV_VAR[] = L"CRYOFIX_LAA_RESTART";
constexpr wchar_t PATCH_ENV_VAR[] = L"CRYOFIX_LAA_PATCH";

enum class PatchResult {
    Patched,
    Declined,
    Failed
};

struct SteamStubProfile {
    size_t fileSize;
    size_t textOffset;
    size_t textEncryptedSize;
    size_t keyOffset;
    size_t ivOffset;
    DWORD entryPoint;
    uint32_t patchedHash;
};

constexpr SteamStubProfile CRYOSTASIS_STEAM_PROFILE{
    0x33F000,   // fileSize
    0x1000,     // textOffset
    0x277FF0,   // textEncryptedSize
    0x33DB40,   // keyOffset
    0x33D820,   // ivOffset
    0x2131A1,   // entryPoint
    0xE722D4B2  // patchedHash (LAA + CheckSum=0 + unstubbed)
};

// ========================
// Error & Path Helpers
// ========================

// The renderer may already be hiding and confining the pointer when
// DirectInput starts. Keep the game disabled during the modal message loop.
inline int Prompt(const wchar_t* message, UINT style) {
    HWND owner = GetActiveWindow();
    RECT before{};
    bool sized = owner && GetWindowRect(owner,&before) && !IsRectEmpty(&before);
    HWND capture = GetCapture();
    RECT clip{};
    const RECT desktop{GetSystemMetrics(SM_XVIRTUALSCREEN),GetSystemMetrics(SM_YVIRTUALSCREEN),
                       GetSystemMetrics(SM_XVIRTUALSCREEN)+GetSystemMetrics(SM_CXVIRTUALSCREEN),
                       GetSystemMetrics(SM_YVIRTUALSCREEN)+GetSystemMetrics(SM_CYVIRTUALSCREEN)};
    bool confined = owner && owner == GetForegroundWindow() && GetClipCursor(&clip) &&
                    !EqualRect(&desktop,&clip);
    if (capture) ReleaseCapture();
    if (confined) ClipCursor(nullptr);
    int shown = 0;
    do { ++shown; } while (ShowCursor(TRUE) < 0);
    HCURSOR previous = SetCursor(LoadCursorW(nullptr,MAKEINTRESOURCEW(32512)));
    int result = MessageBoxW(owner,message,L"CryoFix",style | MB_SETFOREGROUND |
                             MB_TOPMOST | (owner ? MB_APPLMODAL : MB_TASKMODAL));
    // Cryostasis can collapse its window on deactivation during DX10 startup.
    RECT after{};
    if (sized && IsWindow(owner) && !IsIconic(owner) &&
        GetWindowRect(owner,&after) && IsRectEmpty(&after)) {
        SetWindowPos(owner,nullptr,before.left,before.top,before.right-before.left,
                     before.bottom-before.top,SWP_NOACTIVATE | SWP_NOZORDER);
    }
    SetCursor(previous);
    while (shown-- > 0) ShowCursor(FALSE);
    if (owner && owner == GetForegroundWindow()) {
        if (confined) ClipCursor(&clip);
        if (capture && IsWindow(capture) && !GetCapture()) SetCapture(capture);
    }
    return result;
}

inline void ShowError(const wchar_t* message) {
    Prompt(message,MB_ICONERROR);
}

// Validation Helpers
// ========================

inline bool CheckBounds(size_t offset, size_t size, size_t bufferSize, const char* context, char* outError, size_t errorSize) {
    if (offset <= bufferSize && size <= bufferSize - offset) return true;
    snprintf(outError, errorSize, "%s exceeds bounds (offset=0x%zX, size=0x%zX, bufferSize=%zu).",
             context, offset, size, bufferSize);
    return false;
}

inline bool SectionNameEquals(const IMAGE_SECTION_HEADER& section, const char* name) {
    return strncmp(reinterpret_cast<const char*>(section.Name), name, IMAGE_SIZEOF_SHORT_NAME) == 0;
}

// ========================
// PE Header Wrapper
// ========================

class PEFile {
public:
    explicit PEFile(std::vector<uint8_t>& buffer) : m_buffer(buffer) {}

    bool Validate(char* outError, size_t errorSize) {
        if (m_buffer.size() < sizeof(IMAGE_DOS_HEADER)) {
            snprintf(outError, errorSize, "File too small (%zu bytes, need at least %zu).",
                     m_buffer.size(), sizeof(IMAGE_DOS_HEADER));
            return false;
        }

        if (DosHeader()->e_magic != IMAGE_DOS_SIGNATURE) {
            snprintf(outError, errorSize, "Invalid DOS signature (0x%04X, expected 0x%04X).",
                     DosHeader()->e_magic, IMAGE_DOS_SIGNATURE);
            return false;
        }

        if (DosHeader()->e_lfanew < static_cast<LONG>(sizeof(IMAGE_DOS_HEADER))) {
            snprintf(outError, errorSize, "Invalid e_lfanew value (%ld, must be at least %zu).",
                     static_cast<long>(DosHeader()->e_lfanew), sizeof(IMAGE_DOS_HEADER));
            return false;
        }

        if (!CheckBounds(static_cast<size_t>(DosHeader()->e_lfanew), sizeof(IMAGE_NT_HEADERS32),
                         m_buffer.size(), "NT header", outError, errorSize)) {
            return false;
        }

        if (NtHeaders()->Signature != IMAGE_NT_SIGNATURE) {
            snprintf(outError, errorSize, "Invalid NT signature (0x%08lX, expected 0x%08X).",
                     static_cast<unsigned long>(NtHeaders()->Signature), IMAGE_NT_SIGNATURE);
            return false;
        }

        const auto& header = *NtHeaders();
        if (header.FileHeader.Machine != IMAGE_FILE_MACHINE_I386 ||
            header.FileHeader.SizeOfOptionalHeader != sizeof(IMAGE_OPTIONAL_HEADER32) ||
            header.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC ||
            !(header.FileHeader.Characteristics & IMAGE_FILE_EXECUTABLE_IMAGE) ||
            (header.FileHeader.Characteristics & IMAGE_FILE_DLL)) {
            snprintf(outError, errorSize, "Expected an x86 PE32 executable.");
            return false;
        }
        if (header.FileHeader.NumberOfSections > 96 || !header.FileHeader.NumberOfSections) {
            snprintf(outError, errorSize, "Invalid PE section count.");
            return false;
        }

        size_t sectionHeadersOffset = static_cast<size_t>(DosHeader()->e_lfanew) +
            offsetof(IMAGE_NT_HEADERS32, OptionalHeader) + NtHeaders()->FileHeader.SizeOfOptionalHeader;
        size_t sectionHeadersSize = static_cast<size_t>(NtHeaders()->FileHeader.NumberOfSections) * sizeof(IMAGE_SECTION_HEADER);

        if (!CheckBounds(sectionHeadersOffset, sectionHeadersSize, m_buffer.size(),
                         "Section headers", outError, errorSize)) {
            return false;
        }

        const auto& opt = header.OptionalHeader;
        if (opt.SizeOfHeaders < sectionHeadersOffset + sectionHeadersSize ||
            opt.SizeOfHeaders > m_buffer.size() || opt.SizeOfImage < opt.SizeOfHeaders ||
            opt.AddressOfEntryPoint >= opt.SizeOfImage) {
            snprintf(outError, errorSize, "Invalid PE image or header size.");
            return false;
        }
        for (WORD i = 0; i < SectionCount(); ++i) {
            const auto& sec = Sections()[i];
            if (sec.SizeOfRawData && (sec.PointerToRawData < opt.SizeOfHeaders ||
                !CheckBounds(sec.PointerToRawData, sec.SizeOfRawData, m_buffer.size(),
                             "Section data", outError, errorSize))) {
                snprintf(outError, errorSize, "Invalid section data.");
                return false;
            }
            if (!CheckBounds(sec.VirtualAddress, sec.Misc.VirtualSize, opt.SizeOfImage,
                             "Virtual section", outError, errorSize)) return false;
        }
        return true;
    }

    PIMAGE_DOS_HEADER DosHeader() { return reinterpret_cast<PIMAGE_DOS_HEADER>(m_buffer.data()); }
    PIMAGE_NT_HEADERS32 NtHeaders() { return reinterpret_cast<PIMAGE_NT_HEADERS32>(m_buffer.data() + DosHeader()->e_lfanew); }
    PIMAGE_SECTION_HEADER Sections() { return IMAGE_FIRST_SECTION(NtHeaders()); }
    WORD SectionCount() const { return const_cast<PEFile*>(this)->NtHeaders()->FileHeader.NumberOfSections; }

    int FindSectionIndex(const char* name) {
        for (WORD i = 0; i < SectionCount(); ++i) {
            if (SectionNameEquals(Sections()[i], name)) return static_cast<int>(i);
        }
        return -1;
    }

    IMAGE_SECTION_HEADER* FindSection(const char* name) {
        int index = FindSectionIndex(name);
        return index >= 0 ? &Sections()[index] : nullptr;
    }

    bool IsLAAEnabled() const {
        return (const_cast<PEFile*>(this)->NtHeaders()->FileHeader.Characteristics & IMAGE_FILE_LARGE_ADDRESS_AWARE) != 0;
    }
    void EnableLAA() { NtHeaders()->FileHeader.Characteristics |= IMAGE_FILE_LARGE_ADDRESS_AWARE; }
    void ClearChecksum() { NtHeaders()->OptionalHeader.CheckSum = 0; }
    size_t Size() const { return m_buffer.size(); }
    uint8_t* Data() { return m_buffer.data(); }
    std::vector<uint8_t>& Buffer() { return m_buffer; }

private:
    std::vector<uint8_t>& m_buffer;
};

// ========================
// File I/O
// ========================

inline bool ReadBinaryFile(const wchar_t* path, std::vector<uint8_t>& buffer) {
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;

    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file, &size) || size.QuadPart <= 0 || size.QuadPart > 512LL * 1024 * 1024) {
        CloseHandle(file);
        return false;
    }

    size_t total = static_cast<size_t>(size.QuadPart);
    buffer.resize(total);
    size_t offset = 0;
    bool ok = true;
    while (offset < total) {
        DWORD chunk = static_cast<DWORD>((total - offset) > 0x1000000 ? 0x1000000 : (total - offset));
        DWORD readBytes = 0;
        if (!ReadFile(file, buffer.data() + offset, chunk, &readBytes, nullptr) || readBytes == 0) {
            ok = false;
            break;
        }
        offset += readBytes;
    }

    CloseHandle(file);
    if (!ok) buffer.clear();
    return ok;
}

inline bool WriteBinaryFile(const wchar_t* path, const std::vector<uint8_t>& buffer, DWORD& outError) {
    HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        outError = GetLastError();
        return false;
    }

    size_t offset = 0;
    bool ok = true;
    while (offset < buffer.size()) {
        DWORD chunk = static_cast<DWORD>((buffer.size() - offset) > 0x1000000 ? 0x1000000 : (buffer.size() - offset));
        DWORD written = 0;
        if (!WriteFile(file, buffer.data() + offset, chunk, &written, nullptr) || written != chunk) {
            outError = GetLastError();
            ok = false;
            break;
        }
        offset += written;
    }

    if (ok && !FlushFileBuffers(file)) { outError = GetLastError(); ok = false; }
    CloseHandle(file);
    if (!ok) DeleteFileW(path);
    return ok;
}

inline bool MoveFileWithRetry(const wchar_t* from, const wchar_t* to, DWORD flags) {
    for (int i = 0; i < 20; ++i) {
        if (MoveFileExW(from, to, flags)) return true;
        DWORD err = GetLastError();
        if (err != ERROR_SHARING_VIOLATION && err != ERROR_LOCK_VIOLATION && err != ERROR_ACCESS_DENIED)
            return false;
        Sleep(100);
    }
    return false;
}

// ========================
// Hashing & Crypto
// ========================

inline uint32_t Rotl32(uint32_t value, int count) {
    return (value << count) | (value >> (32 - count));
}

inline uint32_t MurmurHash3(const uint8_t* data, size_t size, uint32_t seed = 0) {
    uint32_t h1 = seed;
    constexpr uint32_t c1 = 0xCC9E2D51;
    constexpr uint32_t c2 = 0x1B873593;
    const size_t numBlocks = size / 4;

    for (size_t i = 0; i < numBlocks; ++i) {
        uint32_t k1;
        memcpy(&k1, data + i * 4, sizeof(uint32_t));
        k1 *= c1;
        k1 = Rotl32(k1, 15);
        k1 *= c2;
        h1 ^= k1;
        h1 = Rotl32(h1, 13);
        h1 = h1 * 5 + 0xE6546B64;
    }

    const uint8_t* tail = data + numBlocks * 4;
    uint32_t k1 = 0;
    switch (size & 3) {
        case 3: k1 ^= static_cast<uint32_t>(tail[2]) << 16; [[fallthrough]];
        case 2: k1 ^= static_cast<uint32_t>(tail[1]) << 8; [[fallthrough]];
        case 1:
            k1 ^= static_cast<uint32_t>(tail[0]);
            k1 *= c1;
            k1 = Rotl32(k1, 15);
            k1 *= c2;
            h1 ^= k1;
    }

    h1 ^= static_cast<uint32_t>(size);
    h1 ^= h1 >> 16;
    h1 *= 0x85EBCA6B;
    h1 ^= h1 >> 13;
    h1 *= 0xC2B2AE35;
    h1 ^= h1 >> 16;
    return h1;
}

class AES256 {
public:
    explicit AES256(const uint8_t* key) {
        uint8_t p = 1, q = 1;
        do {
            p ^= static_cast<uint8_t>((p << 1) ^ ((p & 0x80) ? 0x1B : 0));
            q ^= static_cast<uint8_t>(q << 1);
            q ^= static_cast<uint8_t>(q << 2);
            q ^= static_cast<uint8_t>(q << 4);
            q ^= static_cast<uint8_t>((q & 0x80) ? 0x09 : 0);

            uint8_t value = static_cast<uint8_t>(
                q ^ RotateLeft(q, 1) ^ RotateLeft(q, 2) ^ RotateLeft(q, 3) ^ RotateLeft(q, 4) ^ 0x63);
            m_sbox[p] = value;
            m_inverseSbox[value] = p;
        } while (p != 1);

        m_sbox[0] = 0x63;
        m_inverseSbox[0x63] = 0;

        for (int i = 0; i < 256; ++i) {
            m_multiply[0][i] = Multiply(static_cast<uint8_t>(i), 14);
            m_multiply[1][i] = Multiply(static_cast<uint8_t>(i), 11);
            m_multiply[2][i] = Multiply(static_cast<uint8_t>(i), 13);
            m_multiply[3][i] = Multiply(static_cast<uint8_t>(i), 9);
        }

        memcpy(m_roundKeys, key, 32);

        uint8_t roundConstant = 1;
        for (int i = 32; i < 15 * 16; i += 4) {
            uint8_t word[4];
            memcpy(word, m_roundKeys + i - 4, 4);

            if (i % 32 == 0) {
                uint8_t first = word[0];
                word[0] = m_sbox[word[1]] ^ roundConstant;
                word[1] = m_sbox[word[2]];
                word[2] = m_sbox[word[3]];
                word[3] = m_sbox[first];
                roundConstant = Multiply(roundConstant, 2);
            } else if (i % 32 == 16) {
                for (uint8_t& value : word) {
                    value = m_sbox[value];
                }
            }

            for (int j = 0; j < 4; ++j) {
                m_roundKeys[i + j] = m_roundKeys[i - 32 + j] ^ word[j];
            }
        }
    }

    void DecryptBlock(const uint8_t* in, uint8_t* out) const {
        uint8_t state[16], shifted[16];
        for (int i = 0; i < 16; ++i) {
            state[i] = in[i] ^ m_roundKeys[14 * 16 + i];
        }

        for (int round = 13;; --round) {
            for (int i = 0; i < 16; ++i) {
                shifted[i] = m_inverseSbox[state[(i - 4 * (i % 4)) & 15]] ^ m_roundKeys[round * 16 + i];
            }
            if (round == 0) break;
            for (int i = 0; i < 16; ++i) {
                int column = i & ~3;
                state[i] = m_multiply[0][shifted[i]] ^
                           m_multiply[1][shifted[column + ((i + 1) & 3)]] ^
                           m_multiply[2][shifted[column + ((i + 2) & 3)]] ^
                           m_multiply[3][shifted[column + ((i + 3) & 3)]];
            }
        }

        memcpy(out, shifted, 16);
    }

private:
    static uint8_t RotateLeft(uint8_t value, int count) {
        return static_cast<uint8_t>((value << count) | (value >> (8 - count)));
    }

    static uint8_t Multiply(uint8_t a, uint8_t b) {
        uint8_t result = 0;
        for (; b; b >>= 1) {
            if (b & 1) result ^= a;
            a = static_cast<uint8_t>((a << 1) ^ ((a & 0x80) ? 0x1B : 0));
        }
        return result;
    }

    uint8_t m_sbox[256];
    uint8_t m_inverseSbox[256];
    uint8_t m_multiply[4][256];
    uint8_t m_roundKeys[15 * 16];
};

// ========================
// SteamStub & ASLR Checks
// ========================

inline void ReadSteamStubData(const std::vector<uint8_t>& buffer, size_t offset, uint8_t* outData, size_t size) {
    for (size_t i = 0; i < size; i += 4) {
        uint32_t value, previous;
        memcpy(&value, buffer.data() + offset + i, sizeof(uint32_t));
        memcpy(&previous, buffer.data() + offset + i - 4, sizeof(uint32_t));
        value ^= previous;
        memcpy(outData + i, &value, sizeof(uint32_t));
    }
}

inline bool IsModuleLAA(HMODULE hModule) {
    if (!hModule) return false;
    auto* dos = reinterpret_cast<PIMAGE_DOS_HEADER>(hModule);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < static_cast<LONG>(sizeof(IMAGE_DOS_HEADER)))
        return false;
    auto* nt = reinterpret_cast<PIMAGE_NT_HEADERS32>(reinterpret_cast<uint8_t*>(hModule) + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
    return (nt->FileHeader.Characteristics & IMAGE_FILE_LARGE_ADDRESS_AWARE) != 0;
}

inline bool HasSteamStub(HMODULE hModule) {
    if (!hModule) return false;
    auto* dos = reinterpret_cast<PIMAGE_DOS_HEADER>(hModule);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < static_cast<LONG>(sizeof(IMAGE_DOS_HEADER)))
        return false;
    auto* nt = reinterpret_cast<PIMAGE_NT_HEADERS32>(reinterpret_cast<uint8_t*>(hModule) + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.NumberOfSections == 0)
        return false;
    return SectionNameEquals(IMAGE_FIRST_SECTION(nt)[nt->FileHeader.NumberOfSections - 1], ".bind");
}

inline bool IsSteamStubBroken(HMODULE hModule) {
    return reinterpret_cast<uintptr_t>(hModule) != STEAM_IMAGE_BASE && HasSteamStub(hModule);
}

inline bool RemoveSteamStub(PEFile& pe, const SteamStubProfile* profiles = &CRYOSTASIS_STEAM_PROFILE, size_t profileCount = 1) {
    std::vector<uint8_t>& buffer = pe.Buffer();
    IMAGE_SECTION_HEADER* bindSection = pe.FindSection(".bind");
    if (!bindSection || bindSection->PointerToRawData > buffer.size()) return false;

    const SteamStubProfile* match = nullptr;
    for (size_t i = 0; i < profileCount; ++i) {
        if (buffer.size() == profiles[i].fileSize) {
            match = &profiles[i];
            break;
        }
    }
    if (!match) return false;

    if (match->textOffset + match->textEncryptedSize > buffer.size() ||
        match->keyOffset < 4 || match->keyOffset + 32 > buffer.size() ||
        match->ivOffset < 4 || match->ivOffset + 32 > buffer.size()) {
        return false;
    }

    uint8_t key[32], iv[32];
    ReadSteamStubData(buffer, match->keyOffset, key, sizeof(key));
    ReadSteamStubData(buffer, match->ivOffset, iv, sizeof(iv));

    AES256 aes(key);
    uint8_t* text = buffer.data() + match->textOffset;

    std::vector<uint8_t> encrypted(16 + match->textEncryptedSize);
    memcpy(encrypted.data(), iv + 16, 16);
    memcpy(encrypted.data() + 16, text, match->textEncryptedSize);
    aes.DecryptBlock(iv, iv);

    const uint8_t* previous = iv;
    for (size_t i = 0; i < match->textEncryptedSize; i += 16) {
        aes.DecryptBlock(encrypted.data() + i, text + i);
        for (int j = 0; j < 16; ++j) {
            text[i + j] ^= previous[j];
        }
        previous = encrypted.data() + i;
    }

    memset(buffer.data() + sizeof(IMAGE_DOS_HEADER), 0,
           static_cast<size_t>(pe.DosHeader()->e_lfanew) - sizeof(IMAGE_DOS_HEADER));

    pe.NtHeaders()->OptionalHeader.AddressOfEntryPoint = match->entryPoint;
    pe.NtHeaders()->OptionalHeader.SizeOfImage = bindSection->VirtualAddress;
    pe.NtHeaders()->FileHeader.NumberOfSections--;

    buffer.resize(bindSection->PointerToRawData);
    memset(bindSection, 0, sizeof(IMAGE_SECTION_HEADER));

    return MurmurHash3(buffer.data(), buffer.size()) == match->patchedHash;
}

// ========================
// File Replacement
// ========================

// Exclusive staging coordinates simultaneous attempts. Never remove a file
// which this invocation did not create, including stale staging files.
inline bool ReplaceExecutable(const std::wstring& exePath, const std::vector<uint8_t>& original,
                              const std::vector<uint8_t>& replacement, std::wstring& backup,
                              std::wstring& error,
                              bool (*move)(const wchar_t*,const wchar_t*,DWORD) = MoveFileWithRetry) {
    backup.clear();
    error.clear();
    const std::wstring stage = exePath + L".new";
    DWORD writeError = 0;
    if (original.empty() || replacement.empty() || exePath.size()+10 >= MAX_PATH) {
        error = L"Invalid executable size or path.";
        return false;
    }
    if (!WriteBinaryFile(stage.c_str(), replacement, writeError)) {
        error = L"Could not create " + stage + L" (error " + std::to_wstring(writeError) +
                L"). Existing files are never overwritten.";
        return false;
    }
    struct OwnedStage {
        const wchar_t* path;
        ~OwnedStage() { if (path) DeleteFileW(path); }
    } owned{stage.c_str()};
    std::vector<uint8_t> check;
    if (!ReadBinaryFile(stage.c_str(),check) || check != replacement) {
        error = L"The staged executable failed verification.";
        return false;
    }
    if (!ReadBinaryFile(exePath.c_str(),check) || check != original) {
        error = L"The original executable changed before installation.";
        return false;
    }
    for (unsigned n = 0; n < 10000; ++n) {
        auto candidate = exePath + L".bak";
        if (n) candidate += std::to_wstring(n);
        if (move(exePath.c_str(),candidate.c_str(),MOVEFILE_WRITE_THROUGH)) {
            backup = candidate;
            break;
        }
        DWORD code = GetLastError();
        if (code != ERROR_ALREADY_EXISTS && code != ERROR_FILE_EXISTS) {
            error = L"Could not back up the original (error " + std::to_wstring(code) + L").";
            return false;
        }
    }
    if (backup.empty()) { error = L"No free backup name."; return false; }
    if (ReadBinaryFile(backup.c_str(),check) && check == original &&
        move(stage.c_str(),exePath.c_str(),MOVEFILE_WRITE_THROUGH)) {
        owned.path = nullptr;
        return true;
    }
    error = L"Failed to verify the backup or install the patch.";
    if (move(backup.c_str(),exePath.c_str(),MOVEFILE_WRITE_THROUGH)) {
        backup.clear();
        error += L" Restored the original.";
    } else {
        error += L" Restore the original manually from " + backup;
    }
    return false;
}

inline bool PreparePatch(const std::vector<uint8_t>& original, std::vector<uint8_t>& output) {
    char hash[65]{}, error[256]{};
    if (!digestBytes(original.data(),original.size(),hash)) return false;
    const char* target = laaTarget(hash);
    if (!target) return false;
    auto bytes = original;
    PEFile image(bytes);
    if (!image.Validate(error,sizeof error)) return false;
    image.EnableLAA();
    image.ClearChecksum();
    if (!strcmp(hash,steam) && !RemoveSteamStub(image)) return false;
    if (!image.Validate(error,sizeof error) || !image.IsLAAEnabled() ||
        !digestBytes(bytes.data(),bytes.size(),hash) || strcmp(hash,target)) return false;
    output.swap(bytes);
    return true;
}

inline void WaitForPreviousInstance() {
    wchar_t value[16];
    DWORD len = GetEnvironmentVariableW(RESTART_ENV_VAR, value, 16);
    if (len == 0 || len >= 16) return;

    SetEnvironmentVariableW(RESTART_ENV_VAR, nullptr);

    wchar_t* end = nullptr;
    DWORD pid = wcstoul(value, &end, 10);
    if (!pid || *end || pid == GetCurrentProcessId()) return;
    HANDLE hProcess = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (hProcess) {
        WaitForSingleObject(hProcess, 10000);
        CloseHandle(hProcess);
    }
}

inline bool StartNewInstance(const std::wstring& exePath) {
    SetEnvironmentVariableW(RESTART_ENV_VAR, std::to_wstring(GetCurrentProcessId()).c_str());
    SetEnvironmentVariableW(PATCH_ENV_VAR, nullptr);

    std::wstring commandLine = GetCommandLineW();
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};

    if (!CreateProcessW(exePath.c_str(), commandLine.empty() ? nullptr : &commandLine[0],
                        nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        DWORD err = GetLastError();
        SetEnvironmentVariableW(RESTART_ENV_VAR, nullptr);
        SetEnvironmentVariableW(PATCH_ENV_VAR, nullptr);
        SetLastError(err);
        return false;
    }

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

inline UINT PatchMode(UINT configured) {
    wchar_t value[3]{};
    DWORD length = GetEnvironmentVariableW(PATCH_ENV_VAR, value, 3);
    SetEnvironmentVariableW(PATCH_ENV_VAR,nullptr);
    if (configured != 1 && configured != 2) return 0;
    if (!length) return configured;
    return length == 1 && value[0] == L'1' ? 2 : 0;
}

inline bool HasLargeAddressSpace() {
    MEMORYSTATUSEX status{};
    status.dwLength = sizeof(status);
    return GlobalMemoryStatusEx(&status) && status.ullTotalVirtual > 0x80000000ULL;
}

inline PatchResult PerformLAAPatch(const wchar_t* path, bool confirm) {
    std::vector<uint8_t> original, patched;
    if (!ReadBinaryFile(path,original) || !PreparePatch(original,patched)) {
        ShowError(L"The input or output executable failed verification. No files changed.");
        return PatchResult::Failed;
    }
    const wchar_t* name = wcsrchr(path,L'\\');
    std::wstring question = L"Enable Large Address Aware for ";
    question += name ? name+1 : path;
    question += L"?\n\n"
            L"This modifies the selected executable, removes the Steam wrapper if present, "
            L"and saves the original as .bak or .bakN. The game will restart.\n\n"
            L"Choose No to disable this prompt in CryoFix.ini.";
    if (confirm && Prompt(question.c_str(),
            MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
        return PatchResult::Declined;
    std::wstring backup, error;
    if (!ReplaceExecutable(path,original,patched,backup,error)) {
        ShowError(error.c_str());
        return PatchResult::Failed;
    }
    return PatchResult::Patched;
}
} // namespace laa
