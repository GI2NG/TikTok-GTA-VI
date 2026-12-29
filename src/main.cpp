// TikTok sur le téléphone de GTA VI, pour Tequila 0.8.1 (mode Native). Un seul fichier : TikTok.asi, à mettre dans le dossier mods.
// D'après l'idée de dimovitus/gta6-tiktok-mod, entièrement réécrit.
#include "common.hpp"

#include <cstring>

static std::wstring folder_of(const std::wstring& path) {
    size_t cut = path.find_last_of(L"\\/");
    return cut == std::wstring::npos ? L"" : path.substr(0, cut + 1);
}
static std::wstring parent_of(const std::wstring& folder) { return folder.empty() ? L"" : folder_of(folder.substr(0, folder.size() - 1)); }

static std::wstring module_path(HMODULE module) {
    std::wstring path(2048, L'\0');
    path.resize(GetModuleFileNameW(module, path.data(), DWORD(path.size())));
    return path;
}

static void find_folders() {
    g_paths.program = folder_of(module_path(nullptr));
    std::wstring name = g_paths.program.size() > 7 ? g_paths.program.substr(g_paths.program.size() - 8) : L"";
    g_paths.root = _wcsicmp(name.c_str(), L"\\native\\") == 0 ? parent_of(g_paths.program) : g_paths.program;
    // ViceHook charge une copie des .asi depuis %TEMP% : nos fichiers restent alors dans mods.
    g_paths.home = folder_of(module_path(g_self));
    wchar_t temp[MAX_PATH + 1];
    DWORD size = GetTempPathW(MAX_PATH + 1, temp);
    if (size && size <= MAX_PATH && _wcsnicmp(g_paths.home.c_str(), temp, size) == 0) {
        g_paths.home = g_paths.program + L"mods\\";
        if (GetFileAttributesW(g_paths.home.c_str()) == INVALID_FILE_ATTRIBUTES) g_paths.home = g_paths.root + L"mods\\";
        if (GetFileAttributesW(g_paths.home.c_str()) == INVALID_FILE_ATTRIBUTES) g_paths.home = g_paths.program;
    }
}

// Les images posées par les versions précédentes de TikTok.asi se remplacent. Une image choisie par le joueur, non.
static bool is_old_picture(const std::wstring& path) {
    constexpr uint64_t old[] = {0xb8841cb878525978};
    std::string bytes;
    if (!read_file(path, bytes, 1024 * 1024)) return false;
    uint64_t sum = 0xcbf29ce484222325;
    for (char c : bytes) sum = (sum ^ uint8_t(c)) * 0x100000001b3;
    for (uint64_t o : old)
        if (sum == o) return true;
    return bytes.empty();
}

// L'icône du téléphone est un petit script de VISE. On le pose s'il manque, et on le met à jour s'il est de nous.
static void put_icon() {
    std::wstring vise = module_path(GetModuleHandleW(L"vise_core.dll"));
    std::wstring folder = GetModuleHandleW(L"vise_core.dll") ? folder_of(vise) : is_file(g_paths.program + L"vise_core.dll") ? g_paths.program : is_file(g_paths.root + L"vise_core.dll") ? g_paths.root : L"";
    if (folder.empty()) return logf("VISE absent : pas d'icône sur le téléphone, TikTok s'ouvre avec F7");
    folder += L"scripts\\";
    CreateDirectoryW(folder.c_str(), nullptr);
    CreateDirectoryW((folder + L"tiktok").c_str(), nullptr);
    std::wstring picture = folder + L"tiktok\\icon.png", script = folder + L"tiktok.luau";
    std::string shown;
    bool good = true, fresh = !is_file(picture) || is_old_picture(picture);
    if (fresh) good = write_file(picture, resource(kIcon));
    else if (read_file(picture, shown, 1024 * 1024) && shown != resource(kIcon)) logf("Icône du téléphone : image personnelle gardée (%s)", narrow(picture).c_str());
    std::string_view ours = resource(kScript);
    std::string there;
    if (is_file(script)) read_file(script, there, 256 * 1024);
    if (there.empty() || (there.find("TikTok.asi (icône ") != std::string::npos && there != ours)) {
        good = write_file(script, ours) && good;
        fresh = true;
    }
    if (fresh) logf(good ? "Icône du téléphone posée dans %s" : "Icône du téléphone : impossible d'écrire dans %s", narrow(folder).c_str());
}

// L'ancien mod ferait tout en double. S'il est encore là, Tequila croit le charger, et rien ne se passe.
using LoadLibraryFn = HMODULE(WINAPI*)(LPCWSTR, HANDLE, DWORD);
static LoadLibraryFn g_load = nullptr;
static HMODULE WINAPI on_load(LPCWSTR path, HANDLE file, DWORD flags) {
    const wchar_t* cut = path ? wcsrchr(path, L'\\') : nullptr;
    if (path && _wcsicmp(cut ? cut + 1 : path, L"vodka_tiktok.dll") == 0) {
        logf("Ancien mod ignoré : %s (tu peux le supprimer)", narrow(path).c_str());
        return g_self;
    }
    return g_load(path, file, flags);
}

static DWORD WINAPI warn(void*) {
    MessageBoxW(nullptr, L"L'ancien mod TikTok (vodka_tiktok.dll) est encore installé et tourne déjà.\n\nSupprime-le du dossier mods, puis relance le jeu.", L"TikTok.asi",
                MB_OK | MB_ICONWARNING | MB_TOPMOST | MB_SETFOREGROUND);
    return 0;
}

static void start() {
    // Une seule fois par partie, et jamais déchargé : nos fonctions restent en place.
    std::wstring once = L"Local\\TikTok-asi-" + std::to_wstring(GetCurrentProcessId());
    if (!CreateMutexW(nullptr, FALSE, once.c_str()) || GetLastError() == ERROR_ALREADY_EXISTS) return;
    HMODULE pinned;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<const wchar_t*>(&start), &pinned);

    find_folders();
    wchar_t local[MAX_PATH];
    DWORD size = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
    g_paths.data = size && size < MAX_PATH ? std::wstring(local) + L"\\VodkaTikTok" : g_paths.home + L"TikTok";  // (celui de l'ancien mod : la connexion à TikTok est gardée)
    CreateDirectoryW(g_paths.data.c_str(), nullptr);
    log_open(g_paths.home + L"TikTok.log");
    logf("TikTok.asi " VERSION_TEXT ", dans %s", narrow(g_paths.home).c_str());
    config_load(true);
    if (!g_config.enabled) return logf("Enabled=0 : rien n'est chargé");
    if (GetModuleHandleW(L"vodka_tiktok.dll")) {
        logf("L'ancien mod (vodka_tiktok.dll) tourne déjà : supprime-le et relance le jeu. Rien n'est chargé");
        if (HANDLE thread = CreateThread(nullptr, 0, warn, nullptr, 0, nullptr)) CloseHandle(thread);
        return;
    }
    if (HMODULE tequila = GetModuleHandleW(L"tequila_native.dll")) g_load = reinterpret_cast<LoadLibraryFn>(patch_import(tequila, "kernel32.dll", "LoadLibraryExW", reinterpret_cast<void*>(&on_load)));
    put_icon();
    phone_prepare();
    help_start();
    screen_start();
    phone_start();
    logf("Prêt");
}

extern "C" BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, void*) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = self;
        DisableThreadLibraryCalls(self);
        start();
    }
    return TRUE;
}
