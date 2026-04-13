#include <iostream>
#include <Windows.h>
#include <Psapi.h>
#include <vector>
#include <string>

#pragma comment(lib, "Psapi.lib")

bool CopyToClipboard(const std::string& text) {
    // Open the clipboard
    if (!OpenClipboard(nullptr)) {
        std::cerr << "Failed to open clipboard.\n";
        return false;
    }

    // Clear existing contents
    if (!EmptyClipboard()) {
        std::cerr << "Failed to empty clipboard.\n";
        CloseClipboard();
        return false;
    }

    // Allocate global memory for the text
    size_t size = (text.size() + 1) * sizeof(char); // include null terminator
    HGLOBAL hGlobal = GlobalAlloc(GMEM_MOVEABLE, size);
    if (!hGlobal) {
        std::cerr << "GlobalAlloc failed.\n";
        CloseClipboard();
        return false;
    }

    // Copy the string into the allocated memory
    char* pGlobal = static_cast<char*>(GlobalLock(hGlobal));
    memcpy(pGlobal, text.c_str(), size);
    GlobalUnlock(hGlobal);

    // Set clipboard data
    if (!SetClipboardData(CF_TEXT, hGlobal)) {
        std::cerr << "SetClipboardData failed.\n";
        GlobalFree(hGlobal);
        CloseClipboard();
        return false;
    }

    // Close the clipboard
    CloseClipboard();
    return true;
}

std::string decToHex(uint64_t n)
{
    if (n == 0) return "0x0";

    char buf[32];
    sprintf_s(buf, "0x%llX", n);
    return buf;
}

bool rpm32(HANDLE process, uint32_t addr, uint32_t& out)
{
    SIZE_T bytes = 0;

    std::cout << "[RPM] Reading @ " << decToHex(addr) << " ... ";

    if (!ReadProcessMemory(process, (LPCVOID)addr, &out, sizeof(uint32_t), &bytes)) {
        std::cout << "FAILED (err=" << GetLastError() << ")\n";
        return false;
    }

    std::cout << "OK -> " << decToHex(out)
        << " (" << bytes << " bytes)\n";

    return true;
}

uintptr_t follow_offsets(HANDLE process, uintptr_t base, const std::vector<uint32_t>& offsets) {
    uint32_t address = 0;

    // First dereference (CE-style)
    if (!ReadProcessMemory(process, (LPCVOID)base, &address, sizeof(address), nullptr))
        return 0;

    for (size_t i = 0; i < offsets.size(); i++) {
        uint32_t current = address + offsets[i];

        if (i != offsets.size() - 1) {
            if (!ReadProcessMemory(process, (LPCVOID)current, &address, sizeof(address), nullptr))
                return 0;
        }
        else {
            address = current; // final address
        }
    }

    return address;
}

uintptr_t get_module_base(HANDLE process, const wchar_t* target) {

    std::cout << "\n[MODULE] Searching for: ";
    std::wcout << target << std::endl;

    HMODULE hMods[1024];
    DWORD cbNeeded;

    if (!EnumProcessModulesEx(process, hMods, sizeof(hMods), &cbNeeded, LIST_MODULES_ALL)) {
        std::cout << "[MODULE] EnumProcessModulesEx FAILED\n";
        return 0;
    }

    int count = cbNeeded / sizeof(HMODULE);

    for (int i = 0; i < count; i++) {

        wchar_t name[MAX_PATH];

        if (GetModuleBaseNameW(process, hMods[i], name, MAX_PATH)) {

            std::wcout << L"[MODULE] Found: " << name
                << L" @ " << (void*)hMods[i] << std::endl;

            if (_wcsicmp(name, target) == 0) {
                std::cout << "[MODULE] MATCH -> " << decToHex((uintptr_t)hMods[i]) << "\n";
                return (uintptr_t)hMods[i];
            }
        }
    }

    std::cout << "[MODULE] NOT FOUND\n";
    return 0;
}

int main()
{

    int AnyDeskCode = 0;
    HWND hwnd = NULL;
    DWORD pid = 0;

    std::cout << "[MAIN] Waiting for window...\n";

    while (!hwnd) {
        hwnd = FindWindowA("ad_win#3\n", "AnyDesk");
        Sleep(5);
    }

    std::cout << "[MAIN] Window found: " << hwnd << "\n";

    GetWindowThreadProcessId(hwnd, &pid);
    std::cout << "[MAIN] PID: " << pid << "\n";

    HANDLE process = OpenProcess(PROCESS_ALL_ACCESS, FALSE, pid);
    if (!process) {
        std::cout << "[MAIN] Failed to open process\n";
        return 0;
    }

    uintptr_t moduleBase = get_module_base(process, L"AnyDesk.exe");
    std::vector<uint32_t> offsets = { 0x8, 0x64, 0x20, 0x138, 0x0, 0x8, 0x2C8 };
    uintptr_t baseAddress = moduleBase + 0x01048EC0;

    uintptr_t finalAddress = follow_offsets(process, baseAddress, offsets);

    // Read the address for the code.
    ReadProcessMemory(process, (LPCVOID)(finalAddress), &AnyDeskCode, sizeof(AnyDeskCode), 0);

    std::string Text = std::to_string(AnyDeskCode);
    CopyToClipboard(Text);

    CloseHandle(process);
    Sleep(10000);

    return 0;

}