// Ce qui ouvre et ferme TikTok : l'icône du téléphone (VISE), la touche de TikTok.ini, la manette, et le téléphone lui-même.
#include "common.hpp"

#include <cstring>
#include <vector>

namespace {

constexpr char kMark[] = "__TIKTOK_IPC__ ";

bool g_vise = false;      // VISE parle : lui seul dit alors si le téléphone est sorti
bool g_out = false;       // le téléphone est sorti
bool g_open = false;      // TikTok est ouvert
bool g_started = false;   // le navigateur a servi au moins une fois
bool g_resting = true;
bool g_by_pad = true;     // la dernière commande est venue de la manette : l'aide montre ses boutons
double g_closed_at = 0;  // quand TikTok s'est fermé, le téléphone restant sorti
double g_out_at = 0, g_in_at = 0, g_open_at = 0, g_painted_at = 0, g_open_later = 0;
uint32_t g_painted = 0;

SRWLOCK g_lock = SRWLOCK_INIT;
std::vector<Ask>* g_asked = nullptr;
HANDLE g_event = nullptr;

void watch() { screen_watch(g_out || g_open); }
void remember_playing();

void open_tiktok(const char* how) {
    if (g_open) return;
    g_open = g_started = true;
    g_resting = false;
    g_open_at = g_painted_at = clock_ms();
    bool pad = g_by_pad = g_config.pad && pad_in_use();
    remember_playing();
    logf("TikTok ouvert (%s%s)", how, pad ? ", à la manette" : "");
    watch();
    web_ask(pad ? Ask::OpenPad : Ask::OpenKeys);
    screen_show(true);
    pad_take(true);
}

void close_tiktok(const char* why) {
    if (!g_open) return;
    g_open = false;
    g_open_later = 0;
    logf("TikTok fermé (%s)", why);
    pad_take(false);
    screen_show(false);
    web_ask(Ask::Close);
    g_in_at = g_closed_at = clock_ms();
    watch();
}

void command(Ask ask, bool pad) {
    if (pad != g_by_pad) {
        g_by_pad = pad;
        web_ask(pad ? Ask::UsesPad : Ask::UsesKeys);
    }
    // Rond revient d'une conversation à la liste ; ailleurs, il ferme TikTok.
    if (ask != Ask::Close) web_ask(ask);
    else if (static double asked = -1e9; web_view() == View::Chat && clock_ms() - asked > 1500) {
        asked = clock_ms();  // (si la page n'en fait rien, un second appui ferme quand même)
        web_ask(Ask::Back);
    } else close_tiktok(pad ? "manette" : "clavier");
}

void phone_moved(bool out) {
    if (!out) close_tiktok("téléphone rangé");
    if (out == g_out) return;
    g_out = out;
    double now = clock_ms();
    // (Un seul appui sur Rond ne doit jamais fermer les deux : le journal le montrerait.)
    if (!out && now - g_closed_at < 10000) logf("Téléphone rangé %.1f s après TikTok", (now - g_closed_at) / 1000);
    (out ? g_out_at : g_in_at) = now;
    if (out) {
        // La page se prépare pendant que le joueur cherche l'icône.
        g_started = true;
        g_resting = false;
        web_ask(Ask::Prepare);
        g_open_later = g_config.open_with_phone ? now + 700 : 0;
    } else {
        g_open_later = 0;
    }
    watch();
}

// ---- vise.log ---------------------------------------------------------------------------
//
// Le script de l'icône (scripts\tiktok.luau) y écrit : PHONE_OPEN, OPEN, PHONE_CLOSED, CLOSE.

struct Tail {
    std::wstring path;
    uint64_t at = 0;
    bool seen = false;
    std::string part;  // dernière ligne, pas encore finie
};

uint64_t size_of(const std::wstring& path, bool& there) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    there = GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d) != 0;
    return there ? uint64_t(d.nFileSizeHigh) << 32 | d.nFileSizeLow : 0;
}

void heard(std::string_view line) {
    size_t at = line.find(kMark);
    if (at == std::string_view::npos) return;
    line.remove_prefix(at + sizeof kMark - 1);
    if (!g_vise) logf("VISE : l'icône du téléphone est reliée");
    g_vise = true;
    if (line.rfind("PHONE_OPEN", 0) == 0) phone_moved(true);
    else if (line.rfind("PHONE_CLOSED", 0) == 0) phone_moved(false);
    else if (line.rfind("OPEN", 0) == 0) {
        phone_moved(true);
        open_tiktok("icône du téléphone");
    } else if (line.rfind("CLOSE", 0) == 0) close_tiktok("VISE");
}

// `sure` : demande la taille au fichier lui-même, et pas seulement à son dossier, qui peut avoir du retard.
void follow(Tail& tail, bool sure) {
    bool there;
    uint64_t size = size_of(tail.path, there);
    if (!there) return;
    if (!tail.seen) {
        tail.seen = true;
        logf("VISE : %s suivi", narrow(tail.path).c_str());
    }
    if (size == tail.at && !sure) return;
    HANDLE file = CreateFileW(tail.path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    LARGE_INTEGER real;
    if (GetFileSizeEx(file, &real)) size = uint64_t(real.QuadPart);
    if (size < tail.at) {  // recommencé
        tail.at = 0;
        tail.part.clear();
    }
    LARGE_INTEGER to;
    to.QuadPart = LONGLONG(tail.at);
    SetFilePointerEx(file, to, nullptr, FILE_BEGIN);
    char buffer[8192];
    DWORD got = 0;
    while (tail.at < size && ReadFile(file, buffer, sizeof buffer, &got, nullptr) && got != 0) {
        tail.at += got;
        tail.part.append(buffer, got);
        size_t from = 0, end;
        while ((end = tail.part.find('\n', from)) != std::string::npos) {
            heard(std::string_view(tail.part).substr(from, end - from));
            from = end + 1;
        }
        tail.part.erase(0, from);
        if (tail.part.size() > 65536) tail.part.clear();
    }
    CloseHandle(file);
}

// ---- le jeu, version 1.0.2.1 ------------------------------------------------------------------
//
// Sans VISE, le téléphone se reconnaît au réglage d'image que le jeu pose quand il sort (Tequila : engine/phone_exposure.rs). On lit seulement son
// numéro, -1 quand il n'y en a pas ; lequel est celui du téléphone, on l'apprend au premier appui sur OpenKey.
// Les trois octets de pause viennent de tequila-input/src/mouselook.rs.

constexpr uint32_t kSetModifier = 0x3c23680, kModifierIndex = 0xab4bb04;
constexpr uint32_t kPauses[] = {0x0abbe2e0, 0x0abbe2e1, 0x09848c01};
constexpr uint8_t kSetCode[] = {0x48, 0x83, 0xec, 0x28, 0x89, 0xca, 0x48, 0x8d, 0x0d, 0x33, 0x32, 0xf2, 0x06, 0xe8, 0xae, 0xe9, 0xa5, 0xfc,
                                0x89, 0x05, 0x6c, 0x84, 0xf2, 0x06, 0xc7, 0x05, 0x6a, 0x84, 0xf2, 0x06, 0xff, 0xff, 0xff, 0xff};
const volatile int32_t* g_modifier = nullptr;
const volatile uint8_t* g_pauses[3] = {};
int g_phone = -1;

bool readable(const uint8_t* at, size_t size, const void* module) {
    MEMORY_BASIC_INFORMATION m;
    return VirtualQuery(at, &m, sizeof m) && m.State == MEM_COMMIT && m.AllocationBase == module && !(m.Protect & (PAGE_NOACCESS | PAGE_GUARD)) &&
           at + size <= static_cast<uint8_t*>(m.BaseAddress) + m.RegionSize;
}

int modifier() { return g_modifier ? *g_modifier : -1; }

// Quand TikTok s'ouvre, le jeu n'est pas en pause, quoi que disent ces octets : seul un changement compte.
std::atomic<uint8_t> g_playing[3];
void remember_playing() {
    for (int i = 0; i < 3; ++i) g_playing[i] = g_pauses[i] ? *g_pauses[i] : 0;
}

// ---- clavier --------------------------------------------------------------------------------------

struct Key {
    const KeySet& set;
    Ask ask;
    bool held = true;
    double again = 0;
};

DWORD WINAPI run(void*) {
    std::wstring state = g_paths.data + L"\\telephone.ini";
    g_phone = int(GetPrivateProfileIntW(L"telephone", L"reglage", -1, state.c_str()));
    std::vector<Tail> tails(g_paths.root == g_paths.program ? 1 : 2);
    tails[0].path = g_paths.program + L"vise.log";
    if (tails.size() > 1) tails[1].path = g_paths.root + L"vise.log";
    for (Tail& tail : tails) {
        bool there;
        tail.at = size_of(tail.path, there);  // rien des parties d'avant
    }
    Key keys[] = {
        {g_config.next, Ask::Next}, {g_config.previous, Ask::Previous}, {g_config.louder, Ask::Louder}, {g_config.quieter, Ask::Quieter},
        {g_config.pause, Ask::Pause}, {g_config.mute, Ask::Mute}, {g_config.like, Ask::Like}, {g_config.close, Ask::Close},
        {g_config.next_tab, Ask::NextTab}, {g_config.previous_tab, Ask::PreviousTab},
    };
    bool open_held = true, window_held = true, modified = false;
    double next_settings = 0, next_sure = 0, next_count = 0;
    ScreenCount before{};
    uint32_t helped = 0;
    for (;;) {
        WaitForSingleObject(g_event, 10);
        double now = clock_ms();
        bool sure = now >= next_sure;
        if (sure) next_sure = now + 200;
        for (Tail& tail : tails) follow(tail, sure);

        if (!g_vise && g_phone >= 0) {
            bool is = modifier() == g_phone;
            if (is != modified) {
                modified = is;
                phone_moved(is);
            }
        }
        if (g_open_later && now >= g_open_later) {
            g_open_later = 0;
            open_tiktok("OpenWithPhone");
        }

        // La manette
        std::vector<Ask> asked;
        AcquireSRWLockExclusive(&g_lock);
        asked.swap(*g_asked);
        ReleaseSRWLockExclusive(&g_lock);
        for (Ask ask : asked) {
            if (!g_open) break;
            command(ask, true);
        }

        // Le clavier, si la fenêtre du jeu (ou la nôtre) est devant
        HWND front = GetForegroundWindow();
        DWORD process = 0;
        GetWindowThreadProcessId(front, &process);
        bool ours = front && process == GetCurrentProcessId(), window = web_window_open();
        bool down = g_config.open.down();
        if (down && !open_held && ours && !window) {
            if (g_open) close_tiktok("OpenKey");
            else if (g_vise && !g_out) logf("OpenKey : sors d'abord le téléphone");
            else {
                int number = modifier();
                if (!g_vise && number >= 0 && number != g_phone) {
                    g_phone = number;
                    modified = true;
                    WritePrivateProfileStringW(L"telephone", L"reglage", std::to_wstring(number).c_str(), state.c_str());
                    logf("Téléphone reconnu (réglage n° %d)", number);
                    g_out = true;
                    g_out_at = now;
                }
                open_tiktok("OpenKey");
            }
        }
        open_held = down;
        down = g_config.window.down();
        if (down && !window_held && ours) web_ask(Ask::Window);
        window_held = down;
        for (Key& key : keys) {
            down = key.set.down();
            View view = web_view();
            bool repeats = key.ask == Ask::Louder || key.ask == Ask::Quieter || ((key.ask == Ask::Next || key.ask == Ask::Previous) && (view == View::List || view == View::Chat));
            if (down && ours && !window && g_open && !phone_paused() && (!key.held || (repeats && now >= key.again))) {
                key.again = now + (key.held ? 120 : 400);
                command(key.ask, false);
            }
            key.held = down;
        }

        pad_tick(g_out, g_open);
        screen_tick();

        // Jamais de son sans image : si le téléphone n'est plus dessiné, TikTok se ferme.
        ScreenCount count = screen_count();
        if (count.painted != g_painted) {
            g_painted = count.painted;
            g_painted_at = now;
        }
        if (g_open && !window && now - g_painted_at > 6000) {
            if (count.drawn == 0) logf("L'écran du téléphone n'est jamais dessiné : pas d'image possible");
            close_tiktok("l'écran du téléphone n'est plus dessiné");
        }
        if (!g_out && !g_open && g_started && !g_resting && now - g_in_at > 20000) {
            g_resting = true;
            web_ask(Ask::Rest);
        }
        if (now >= next_count) {
            next_count = now + 15000;
            uint32_t helps = help_paints();
            if (g_open) logf("Images : %.0f/s de TikTok, %.0f/s sur le téléphone ; aide : %.0f/s", (count.pictures - before.pictures) / 15., (count.painted - before.painted) / 15., (helps - helped) / 15.);
            before = count;
            helped = helps;
        }
        if (now >= next_settings) {
            next_settings = now + 1000;
            if (config_changed()) config_load(false);
        }
    }
}

}  // namespace

bool phone_paused() {
    for (int i = 0; i < 3; ++i)
        if (g_pauses[i] && *g_pauses[i] && !g_playing[i]) return true;
    return false;
}

void tiktok_do(Ask what) {
    AcquireSRWLockExclusive(&g_lock);
    if (g_asked->size() < 32) g_asked->push_back(what);
    ReleaseSRWLockExclusive(&g_lock);
    SetEvent(g_event);
}

// Avant que Tequila ne remplace ces fonctions par les siennes.
void phone_prepare() {
    g_asked = new std::vector<Ask>;
    g_event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    auto title = reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr));
    if (!readable(title + kSetModifier, sizeof kSetCode, title) || memcmp(title + kSetModifier, kSetCode, sizeof kSetCode) != 0) return;
    if (readable(title + kModifierIndex, 4, title)) g_modifier = reinterpret_cast<const volatile int32_t*>(title + kModifierIndex);
    for (int i = 0; i < 3; ++i)
        if (readable(title + kPauses[i], 1, title)) g_pauses[i] = title + kPauses[i];
    logf("Jeu 1.0.2.1 reconnu");
}

void phone_start() {
    if (HANDLE thread = CreateThread(nullptr, 0, run, nullptr, 0, nullptr)) CloseHandle(thread);
}
