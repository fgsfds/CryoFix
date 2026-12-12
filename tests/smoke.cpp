#include <windows.h>
#include <stdio.h>
#include <string.h>
int main(int argc, char** argv) {
    // Build as Cryostasis.exe in a dedicated test folder only.
    HMODULE dll = LoadLibraryW(L"dinput8.dll");
    if (!dll) return 1;
    using Factory = HRESULT (WINAPI*)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);
    auto create = reinterpret_cast<Factory>(GetProcAddress(dll, "DirectInput8Create"));
    if (!create) return 2;
    const IID iid = {0xbf798030, 0x483a, 0x4da2, {0xaa,0x99,0x5d,0x64,0xed,0x36,0x97,0x00}};
    for (int i = 0; i < 2; ++i) {
        void* object = nullptr;
        HRESULT hr = create(GetModuleHandleW(nullptr), 0x800, iid, &object, nullptr);
        printf("DirectInput8A: %08lx\n", (unsigned long)hr);
        if (FAILED(hr) || !object) return 3;
        static_cast<IUnknown*>(object)->Release();
    }
    if (argc == 2 && !strcmp(argv[1], "--dump")) {
        // Invoke the registered filter directly without raising a real crash.
        auto filter = SetUnhandledExceptionFilter(nullptr);
        if (!filter) return 4;
        CONTEXT context{};
        RtlCaptureContext(&context);
        EXCEPTION_RECORD record{};
        record.ExceptionCode = 0xe000c001;
        record.ExceptionAddress = reinterpret_cast<void*>(context.Eip);
        EXCEPTION_POINTERS pointers{&record, &context};
        filter(&pointers);
    }
    return 0;
}
