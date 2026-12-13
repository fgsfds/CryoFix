#include "../laa.h"
#include <stdio.h>

static std::vector<uint8_t> makeSyntheticPE(bool withBindSection, bool withLAA) {
    const WORD sectionCount = withBindSection ? 2 : 1;
    const size_t ntOffset = sizeof(IMAGE_DOS_HEADER);
    const size_t secOffset = ntOffset + sizeof(IMAGE_NT_HEADERS32);
    const size_t totalSize = secOffset + sectionCount * sizeof(IMAGE_SECTION_HEADER) + 64;

    std::vector<uint8_t> buf(totalSize, 0);
    auto* dos = reinterpret_cast<PIMAGE_DOS_HEADER>(buf.data());
    dos->e_magic = IMAGE_DOS_SIGNATURE;
    dos->e_lfanew = static_cast<LONG>(ntOffset);

    auto* nt = reinterpret_cast<PIMAGE_NT_HEADERS32>(buf.data() + ntOffset);
    nt->Signature = IMAGE_NT_SIGNATURE;
    nt->FileHeader.Machine = IMAGE_FILE_MACHINE_I386;
    nt->FileHeader.NumberOfSections = sectionCount;
    nt->FileHeader.SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER32);
    nt->FileHeader.Characteristics = IMAGE_FILE_EXECUTABLE_IMAGE | IMAGE_FILE_32BIT_MACHINE | (withLAA ? IMAGE_FILE_LARGE_ADDRESS_AWARE : 0);
    nt->OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR32_MAGIC;
    nt->OptionalHeader.ImageBase = static_cast<DWORD>(laa::STEAM_IMAGE_BASE);
    nt->OptionalHeader.SizeOfHeaders = DWORD(totalSize);
    nt->OptionalHeader.SizeOfImage = 4096;
    nt->OptionalHeader.CheckSum = 0x12345678;

    auto* sec = IMAGE_FIRST_SECTION(nt);
    memcpy(sec[0].Name, ".text", 5);
    if (withBindSection) {
        memcpy(sec[1].Name, ".bind", 5);
    }
    return buf;
}

// Run only our own test binary. The game directory is never used by this test.
static int probe() {
    MEMORYSTATUSEX memory{};
    memory.dwLength = sizeof memory;
    if (!GlobalMemoryStatusEx(&memory)) return 40;
    void* high = VirtualAlloc(nullptr,65536,MEM_RESERVE | MEM_COMMIT | MEM_TOP_DOWN,PAGE_READWRITE);
    bool above = uintptr_t(high) >= 0x80000000u;
    if (high) {
        *static_cast<volatile unsigned*>(high) = 42;
        VirtualFree(high,0,MEM_RELEASE);
    }
    printf("x86 probe: %llu MiB total virtual, allocation above 2 GiB = %d\n",
           memory.ullTotalVirtual/(1024*1024),int(above));
    return laa::HasLargeAddressSpace() && above ? 0 : 41;
}

static int liveTest(const std::wstring& dir) {
    wchar_t self[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr,self,MAX_PATH);
    if (!n || n >= MAX_PATH) return 42;
    std::vector<uint8_t> bytes;
    if (!laa::ReadBinaryFile(self,bytes)) return 43;
    laa::PEFile pe(bytes);
    char error[256]{};
    if (!pe.Validate(error,sizeof error)) return 44;
    pe.EnableLAA();
    pe.ClearChecksum();
    auto path = dir + L"\\probe.exe";
    DWORD code = 0;
    if (!laa::WriteBinaryFile(path.c_str(),bytes,code)) return 45;
    STARTUPINFOW start{};
    start.cb = sizeof start;
    PROCESS_INFORMATION proc{};
    wchar_t args[] = L"probe.exe --probe";
    if (!CreateProcessW(path.c_str(),args,nullptr,nullptr,FALSE,0,nullptr,nullptr,&start,&proc)) return 46;
    CloseHandle(proc.hThread);
    if (WaitForSingleObject(proc.hProcess,15000)!=WAIT_OBJECT_0 ||
        !GetExitCodeProcess(proc.hProcess,&code)) code = 47;
    CloseHandle(proc.hProcess);
    if (!DeleteFileW(path.c_str())) return 48;
    return int(code);
}

// Opt-in interactive desktop test. Only send mouse messages to our own
// test dialog, never to the real patcher or another foreground application.
static HWND testOwner;
static int buttonId;
static bool accessible;
static void CALLBACK checkDialog(HWND,UINT,UINT_PTR timer,DWORD) {
    HWND dialog = GetActiveWindow();
    if (!dialog || dialog == testOwner || GetWindow(dialog,GW_OWNER)!=testOwner) return;
    KillTimer(nullptr,timer);
    HWND button = GetDlgItem(dialog,buttonId);
    RECT bounds{},clip{};
    CURSORINFO info{};
    info.cbSize = sizeof info;
    if (!button || !GetWindowRect(button,&bounds)) {
        PostMessageW(dialog,WM_CLOSE,0,0);
        return;
    }
    POINT p{(bounds.left+bounds.right)/2,(bounds.top+bounds.bottom)/2};
    accessible = !IsWindowEnabled(testOwner) && !GetCapture() && GetClipCursor(&clip) &&
                 PtInRect(&clip,p) && GetCursorInfo(&info) && (info.flags & CURSOR_SHOWING) &&
                 info.hCursor && WindowFromPoint(p)==button;
    ScreenToClient(button,&p);
    PostMessageW(button,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(p.x,p.y));
    PostMessageW(button,WM_LBUTTONUP,0,MAKELPARAM(p.x,p.y));
}

static int dialogTest() {
    testOwner = CreateWindowW(L"STATIC",L"CryoFix cursor test",WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                              100,100,640,480,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if (!testOwner || GetForegroundWindow()!=testOwner) return 51;
    RECT original{}, small{120,160,160,200}, restored{};
    POINT pos{};
    if (!GetCursorPos(&pos) || !GetClipCursor(&original)) return 52;
    int rc = 0;
    for (int id : {IDYES,IDNO}) {
        buttonId = id;
        accessible = false;
        SetCapture(testOwner);
        if (!ClipCursor(&small)) { rc=53; break; }
        SetCursor(nullptr);
        ShowCursor(FALSE);
        int hidden = ShowCursor(FALSE);
        UINT_PTR timer = SetTimer(nullptr,0,350,checkDialog);
        int answer = timer ? laa::Prompt(L"Mouse interaction test only. No files will change.",
                                       MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) : 0;
        bool balanced = ShowCursor(TRUE)==hidden+1;
        ShowCursor(TRUE);
        bool reset = GetCapture()==testOwner && GetClipCursor(&restored) && EqualRect(&small,&restored);
        ReleaseCapture();
        ClipCursor(&original);
        printf("Button %d result %d, accessible %d, balanced %d, restored %d\n",
               id,answer,int(accessible),int(balanced),int(reset));
        if (answer!=id || !accessible || !balanced || !reset) { rc=54; break; }
    }
    ReleaseCapture();
    ClipCursor(&original);
    SetCursorPos(pos.x,pos.y);
    DestroyWindow(testOwner);
    return rc;
}

int main(int argc, char** argv) {
    if (argc==2 && !strcmp(argv[1],"--dialog")) return dialogTest();
    if (argc==2 && !strcmp(argv[1],"--probe")) return probe();
    if (argc == 2 && !strcmp(argv[1],"--gog")) {
        // Optional integration check. Read the installed file without writing it.
        std::vector<uint8_t> input, output, again;
        if (!laa::ReadBinaryFile(L"cryostasis_gog.exe",input) ||
            !laa::PreparePatch(input,output) || output.size()!=input.size() ||
            laa::PreparePatch(output,again)) return 37;
        size_t changed = 0;
        for (size_t i=0; i<input.size(); ++i) {
            if (input[i] == output[i]) continue;
            if ((input[i] ^ output[i]) != IMAGE_FILE_LARGE_ADDRESS_AWARE) return 38;
            ++changed;
        }
        if (changed!=1) return 39;
        puts("GOG in-memory LAA conversion verified");
        return 0;
    }

    if (!gameFilename(L"Cryostasis.exe") || !gameFilename(L"CRYOSTASIS_LAA.EXE") ||
        !gameFilename(L"cryostasis_gog.exe") || gameFilename(L"OtherCryostasis.exe") ||
        gameFilename(L"Cryostasis.exe.bak")) return 34;
    for (auto hash : {steam,steamLaa,steamUnpacked,steamUnpackedLaa,gog,gogLaa})
        if (!supported(hash)) return 35;
    if (supported("unknown") || laaTarget("unknown") || laaTarget(steamUnpackedLaa) ||
        laaTarget(gogLaa) || laaTarget(steamLaa) || laaTarget(steam) != steamUnpackedLaa ||
        laaTarget(steamUnpacked) != steamUnpackedLaa || laaTarget(gog) != gogLaa) return 36;

    char err[256]{};
    // 1. Validate error handling on invalid buffers
    std::vector<uint8_t> tiny(10, 0);
    laa::PEFile tinyPe(tiny);
    if (tinyPe.Validate(err, sizeof(err))) return 1;

    // 2. Validate valid synthetic PE + LAA toggling
    std::vector<uint8_t> peBuf = makeSyntheticPE(false, false);
    laa::PEFile pe(peBuf);
    if (!pe.Validate(err, sizeof(err))) {
        printf("Validate failed: %s\n", err);
        return 2;
    }
    if (pe.IsLAAEnabled()) return 3;
    pe.EnableLAA();
    pe.ClearChecksum();
    if (!pe.IsLAAEnabled()) return 4;
    if (pe.NtHeaders()->OptionalHeader.CheckSum != 0) return 5;

    // 3. SteamStub & Mandatory ASLR detection
    if (laa::HasSteamStub(reinterpret_cast<HMODULE>(peBuf.data()))) return 6;
    std::vector<uint8_t> stubBuf = makeSyntheticPE(true, false);
    auto stubMod = reinterpret_cast<HMODULE>(stubBuf.data());
    if (!laa::HasSteamStub(stubMod)) return 7;
    if (!laa::IsSteamStubBroken(stubMod)) return 8; // Not at 0x400000
    // Only inspect memory owned by the fixture.
    if (laa::IsSteamStubBroken(nullptr)) return 16;
    auto bad = makeSyntheticPE(false,false);
    laa::PEFile invalid(bad);
    auto nt = invalid.NtHeaders();
    nt->FileHeader.Machine = IMAGE_FILE_MACHINE_AMD64;
    if (invalid.Validate(err,sizeof err)) return 17;
    nt->FileHeader.Machine = IMAGE_FILE_MACHINE_I386;
    nt->OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
    if (invalid.Validate(err,sizeof err)) return 18;
    nt->OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR32_MAGIC;
    nt->FileHeader.SizeOfOptionalHeader = 0;
    if (invalid.Validate(err,sizeof err)) return 19;
    nt->FileHeader.SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER32);
    invalid.Sections()[0].PointerToRawData = DWORD(bad.size());
    invalid.Sections()[0].SizeOfRawData = 1;
    if (invalid.Validate(err,sizeof err)) return 20;
    SetEnvironmentVariableW(laa::PATCH_ENV_VAR,L"0");
    if (laa::PatchMode(1)) return 21;
    SetEnvironmentVariableW(laa::PATCH_ENV_VAR,L"1");
    if (laa::PatchMode(0) || laa::PatchMode(1)!=1 || laa::PatchMode(2)!=2 ||
        laa::PatchMode(99)) return 22;

    // 4. MurmurHash3 & AES256 (FIPS-197 Appendix C.3 inverse check)
    if (laa::MurmurHash3(nullptr, 0, 0) != 0) return 9;
    const uint8_t abc[3] = { 'a', 'b', 'c' };
    if (laa::MurmurHash3(abc, 3, 0) != 0xB3DD93FAu) return 10;

    const uint8_t key[32] = {
        0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,
        0x08,0x09,0x0a,0x0b,0x0c,0x0d,0x0e,0x0f,
        0x10,0x11,0x12,0x13,0x14,0x15,0x16,0x17,
        0x18,0x19,0x1a,0x1b,0x1c,0x1d,0x1e,0x1f
    };
    const uint8_t ciphertext[16] = {
        0x8e,0xa2,0xb7,0xca,0x51,0x67,0x45,0xbf,
        0xea,0xfc,0x49,0x90,0x4b,0x49,0x60,0x89
    };
    const uint8_t expectedPlain[16] = {
        0x00,0x11,0x22,0x33,0x44,0x55,0x66,0x77,
        0x88,0x99,0xaa,0xbb,0xcc,0xdd,0xee,0xff
    };
    uint8_t decrypted[16]{};
    laa::AES256 aes(key);
    aes.DecryptBlock(ciphertext, decrypted);
    if (memcmp(decrypted, expectedPlain, 16) != 0) return 11;

    wchar_t tempDir[MAX_PATH]{};
    DWORD n = GetTempPathW(MAX_PATH,tempDir);
    if (!n || n >= MAX_PATH-60) return 23;
    std::wstring dir = std::wstring(tempDir)+L"CryoFix-"+std::to_wstring(GetCurrentProcessId())+
                       L"-"+std::to_wstring(GetTickCount64());
    if (!CreateDirectoryW(dir.c_str(),nullptr)) return 24;
    auto exe = dir+L"\\test.exe", bak = exe+L".bak", stage = exe+L".new";
    std::wstring saved, error;
    DWORD code = 0;
    auto orig = makeSyntheticPE(false,false);
    std::vector<uint8_t> read;
    auto matches = [&](const std::wstring& path, const std::vector<uint8_t>& bytes) {
        return laa::ReadBinaryFile(path.c_str(),read) && read == bytes;
    };
    if (laa::PreparePatch(orig,read) || !read.empty()) return 25;
    if (!laa::WriteBinaryFile(exe.c_str(),orig,code) ||
        !laa::WriteBinaryFile(stage.c_str(),tiny,code)) return 26;
    if (laa::ReplaceExecutable(exe,orig,peBuf,saved,error) || !matches(stage,tiny) ||
        !matches(exe,orig) || !DeleteFileW(stage.c_str())) return 27;
    if (laa::ReplaceExecutable(exe,tiny,peBuf,saved,error) || !matches(exe,orig)) return 28;
    auto failInstall = [](const wchar_t* from,const wchar_t* to,DWORD flags) {
        if (wcsstr(from,L"test.exe.new")) { SetLastError(ERROR_ACCESS_DENIED); return false; }
        return laa::MoveFileWithRetry(from,to,flags);
    };
    if (laa::ReplaceExecutable(exe,orig,peBuf,saved,error,failInstall) ||
        !matches(exe,orig) || GetFileAttributesW(stage.c_str())!=INVALID_FILE_ATTRIBUTES ||
        GetFileAttributesW(bak.c_str())!=INVALID_FILE_ATTRIBUTES) return 29;
    if (!laa::WriteBinaryFile(bak.c_str(),tiny,code) ||
        !laa::WriteBinaryFile((bak+L"1").c_str(),orig,code)) return 30;
    if (!laa::ReplaceExecutable(exe,orig,peBuf,saved,error) || saved != bak+L"2" ||
        !matches(exe,peBuf) || !matches(saved,orig) || !matches(bak,tiny) ||
        !matches(bak+L"1",orig)) return 31;
    for (const auto& file : {exe,bak,bak+L"1",saved})
        if (!DeleteFileW(file.c_str())) return 32;
    BOOL wow = FALSE;
    if (IsWow64Process(GetCurrentProcess(),&wow) && wow) {
        int rc = liveTest(dir);
        if (rc) return rc;
    }
    if (!RemoveDirectoryW(dir.c_str())) return 33;
    puts("LAA validation, disabled mode, backup collisions and rollback passed");
    return 0;
}
