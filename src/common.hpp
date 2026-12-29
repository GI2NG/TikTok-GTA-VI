// TikTok sur le téléphone de GTA VI, pour Tequila : ce que les autres fichiers partagent.
#pragma once
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <unknwn.h>

#include <atomic>
#include <cstdint>
#include <string>
#include <string_view>

struct Paths {
    std::wstring home;     // dossier de TikTok.asi (tous finissent par '\')
    std::wstring program;  // dossier du programme du jeu : native\ en mode Native
    std::wstring root;     // dossier de Tequila
    std::wstring data;     // %LOCALAPPDATA%\VodkaTikTok
};
extern Paths g_paths;
extern HMODULE g_self;

std::string narrow(std::wstring_view text);
std::wstring widen(std::string_view text);
double clock_ms();                                        // millisecondes, précises
std::string_view resource(int number);                    // ce qui est rangé dans TikTok.asi (resources.rc)
bool is_file(const std::wstring& path);
bool write_file(const std::wstring& path, std::string_view bytes);
bool read_file(const std::wstring& path, std::string& bytes, size_t most);
HWND game_window();                                       // la fenêtre du jeu, sinon nullptr
void* patch_import(HMODULE module, const char* dll, const char* name, void* with);
template <class F> F function(HMODULE module, const char* name) {
    return module ? reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(module, name))) : nullptr;
}
HMODULE system_library(const wchar_t* name);

enum Resource { kIcon = 101, kScript = 102, kPage = 103, kSettings = 104 };

// --- journal : TikTok.log, à côté de TikTok.asi -------------------------------
void log_open(const std::wstring& path);
void logf(const char* format, ...) __attribute__((format(printf, 1, 2)));

// --- réglages : TikTok.ini ------------------------------------------------------
constexpr uint32_t kCtrl = 1u << 8, kShift = 1u << 9, kAlt = 1u << 10;
struct KeySet {
    std::atomic<uint32_t> keys[4]{};
    bool down() const;
};
struct Config {
    std::atomic<bool> enabled{true}, pad{true}, help{true}, open_with_phone{false}, chrome_images{false};
    std::atomic<int> volume{100}, symbols{0};  // symbols : 0 comme le jeu, 1 PlayStation, 2 Xbox
    KeySet open, next, previous, louder, quieter, pause, mute, like, close, window, next_tab, previous_tab;
    std::wstring url;  // lue une seule fois, au démarrage
};
extern Config g_config;
void config_load(bool first);
bool config_changed();
uint32_t parse_key(std::string_view name);  // 0 : inconnue

// --- l'écran du téléphone (screen.cpp) -----------------------------------------
void screen_start();                                      // dès le chargement de TikTok.asi
void screen_tick();                                       // de temps en temps
void screen_watch(bool on);                               // le téléphone est sorti
void screen_show(bool on);                                // TikTok est ouvert
void screen_picture(const uint8_t* bgra, uint32_t width, uint32_t height, uint32_t pitch);
void screen_text(const wchar_t* text);                    // un mot à la place de l'image
struct ScreenCount { uint32_t drawn, painted, pictures; double drawn_at; };
ScreenCount screen_count();

// --- l'aide dans l'interface du jeu (plane.cpp, help.cpp, hud.cpp) ---------------------
enum class Act : uint8_t { Login, Verify, Window, Video, Browse, Volume, Tabs, Pause, Resume, Open, Mute, Unmute, Like, Unlike, Back, Quit };
void help_start();
void help_look(bool on);                                  // le téléphone est sorti
void help_show(const Act* acts, int count, bool pad);     // de haut en bas ; aucune : le jeu retrouve ses indications
uint32_t help_paints();
struct HelpLine;
enum class Pictures : uint8_t;
HelpLine help_line(Act act, Pictures pictures);

// --- la page (web.cpp) ------------------------------------------------------------
// Pause : Croix (dans les messages, elle ouvre). Back : Rond, quand il ne ferme pas TikTok.
enum class Ask { Prepare, OpenPad, OpenKeys, Close, Rest, Window, Next, Previous, Louder, Quieter, Pause, Mute, Like, NextTab, PreviousTab, Back, UsesPad, UsesKeys };
void web_ask(Ask what);
bool web_window_open();                                   // la fenêtre de connexion est ouverte
enum class View : uint8_t { Feed, List, Chat, Other };
View web_view();                                          // ce que montre le téléphone

// --- manette (pad.cpp) --------------------------------------------------------------
void pad_tick(bool phone_out, bool open);                 // de temps en temps
bool pad_in_use();                                        // le joueur vient de se servir d'une manette
void pad_take(bool open);                                 // TikTok s'ouvre ou se ferme

// --- téléphone, VISE, clavier (phone.cpp) ---------------------------------------------
void phone_prepare();
void phone_start();
bool phone_paused();                                      // le jeu est en pause
void tiktok_do(Ask what);                                 // depuis la manette ou le clavier ; Close ferme TikTok
