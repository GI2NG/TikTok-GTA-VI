#include "common.hpp"

#include <cstring>

Paths g_paths;
HMODULE g_self = nullptr;

std::string narrow(std::wstring_view text) {
    if (text.empty()) return {};
    int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0, nullptr, nullptr);
    std::string out(size_t(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), out.data(), size, nullptr, nullptr);
    return out;
}

std::wstring widen(std::string_view text) {
    if (text.empty()) return {};
    int size = MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0);
    std::wstring out(size_t(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), out.data(), size);
    return out;
}

double clock_ms() {
    static std::atomic<int64_t> per_second{0};
    int64_t f = per_second.load(std::memory_order_relaxed);
    LARGE_INTEGER v;
    if (f == 0) {
        QueryPerformanceFrequency(&v);
        per_second = f = v.QuadPart;
    }
    QueryPerformanceCounter(&v);
    return double(v.QuadPart) * 1000.0 / double(f);
}

std::string_view resource(int number) {
    HRSRC found = FindResourceW(g_self, MAKEINTRESOURCEW(number), MAKEINTRESOURCEW(10 /* RT_RCDATA */));
    HGLOBAL loaded = found ? LoadResource(g_self, found) : nullptr;
    const void* bytes = loaded ? LockResource(loaded) : nullptr;
    return bytes ? std::string_view(static_cast<const char*>(bytes), SizeofResource(g_self, found)) : std::string_view{};
}

bool is_file(const std::wstring& path) {
    DWORD kind = GetFileAttributesW(path.c_str());
    return kind != INVALID_FILE_ATTRIBUTES && !(kind & FILE_ATTRIBUTE_DIRECTORY);
}

bool write_file(const std::wstring& path, std::string_view bytes) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD done = 0;
    bool good = WriteFile(file, bytes.data(), DWORD(bytes.size()), &done, nullptr) && done == bytes.size();
    CloseHandle(file);
    return good;
}

bool read_file(const std::wstring& path, std::string& bytes, size_t most) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD size = GetFileSize(file, nullptr), done = 0;
    if (size > most) size = DWORD(most);
    bytes.resize(size);
    bool good = ReadFile(file, bytes.data(), size, &done, nullptr) != 0;
    CloseHandle(file);
    bytes.resize(done);
    return good;
}

HWND game_window() {
    struct Search { DWORD process; HWND best; LONG area; } search{GetCurrentProcessId(), nullptr, 0};
    EnumWindows([](HWND window, LPARAM p) -> BOOL {
        auto& s = *reinterpret_cast<Search*>(p);
        DWORD process = 0;
        GetWindowThreadProcessId(window, &process);
        wchar_t name[64];
        RECT r;
        if (process != s.process || !IsWindowVisible(window) || GetWindow(window, GW_OWNER) || !GetClassNameW(window, name, 64) || wcsncmp(name, L"TikTokAsi", 9) == 0 ||
            !GetWindowRect(window, &r))
            return TRUE;
        LONG area = (r.right - r.left) * (r.bottom - r.top);
        if (area > s.area) { s.area = area; s.best = window; }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&search));
    return search.best;
}

HMODULE system_library(const wchar_t* name) { return LoadLibraryExW(name, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); }

// Remplace une fonction importée par `module`. Rend l'ancienne, ou null si elle n'y est pas.
void* patch_import(HMODULE module, const char* dll, const char* name, void* with) {
    auto base = reinterpret_cast<uint8_t*>(module);
    auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return nullptr;
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return nullptr;
    const IMAGE_DATA_DIRECTORY& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (dir.VirtualAddress == 0 || dir.Size == 0) return nullptr;
    void* before = nullptr;
    for (auto entry = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); entry->Name != 0; ++entry) {
        if (_stricmp(reinterpret_cast<char*>(base + entry->Name), dll) != 0 || entry->OriginalFirstThunk == 0) continue;
        auto names = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + entry->OriginalFirstThunk);
        auto slots = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + entry->FirstThunk);
        for (; names->u1.AddressOfData != 0; ++names, ++slots) {
            if (IMAGE_SNAP_BY_ORDINAL64(names->u1.Ordinal)) continue;
            auto by_name = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData);
            if (strcmp(reinterpret_cast<char*>(by_name->Name), name) != 0) continue;
            DWORD old;
            if (!VirtualProtect(&slots->u1.Function, sizeof(void*), PAGE_READWRITE, &old)) continue;
            void* was = InterlockedExchangePointer(reinterpret_cast<void**>(&slots->u1.Function), with);
            VirtualProtect(&slots->u1.Function, sizeof(void*), old, &old);
            if (was != with) before = was;
        }
    }
    return before;
}
