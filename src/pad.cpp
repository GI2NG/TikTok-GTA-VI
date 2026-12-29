// La manette : Xbox, PlayStation et toutes celles que Tequila sait lire.
//
// Tequila Native laisse les mods passer devant lui pour la manette : à chaque image, il regarde quelle fonction occupe la place de
// GameInputCreate dans le jeu et, si ce n'est plus la sienne, lit la manette à travers elle (tequila-input/src/engine.rs). On s'y met seulement
// quand TikTok est ouvert et que le joueur a une manette en main : ses boutons vont alors à TikTok, et le jeu ne les voit pas appuyés. Le reste
// (sticks, gâchettes) va toujours au jeu. TikTok fermé, la place est rendue, et la souris n'a rien remarqué.
#include "common.hpp"

#include <cstring>
#include <vector>

namespace {

enum : uint32_t { kMenu = 0x1, kA = 0x4, kB = 0x8, kX = 0x10, kY = 0x20, kUp = 0x40, kDown = 0x80, kLeft = 0x100, kRight = 0x200, kL1 = 0x400, kR1 = 0x800 };
constexpr uint32_t kMine = kA | kB | kX | kY | kUp | kDown | kLeft | kRight | kL1 | kR1;
constexpr uint32_t kGamepad = 0x40000;                          // GameInputKindGamepad
constexpr HRESULT kNoReading = HRESULT(0x838A0003);              // GAMEINPUT_E_READING_NOT_FOUND

struct Pad {  // GameInputGamepadState
    uint32_t buttons;
    float left_trigger, right_trigger, left_x, left_y, right_x, right_y;
};

// ---- ce que font les boutons -------------------------------------------------------------

SRWLOCK g_lock = SRWLOCK_INIT;
bool g_open = false;
uint32_t g_last = 0;      // boutons enfoncés à la dernière lecture
uint32_t g_carried = 0;   // enfoncés avant que TikTok s'ouvre : ils sont encore au jeu
uint32_t g_after = 0;     // enfoncés quand TikTok s'est fermé : le jeu ne doit pas les voir avant qu'ils soient lâchés
double g_again = 0;       // bouton gardé enfoncé (volume, listes) : prochaine répétition
std::atomic<double> g_used{-1e9}, g_closed{-1e9};

bool beyond(float v, float from) { return v > from || v < -from; }

// Une lecture de la manette. Rend les boutons à cacher au jeu.
uint32_t on_pad(const Pad& p) {
    double now = clock_ms();
    if (p.buttons || p.left_trigger > .2f || p.right_trigger > .2f || beyond(p.left_x, .4f) || beyond(p.left_y, .4f) || beyond(p.right_x, .4f) || beyond(p.right_y, .4f)) g_used = now;
    Ask asked[12];
    int count = 0;
    uint32_t hide = 0;
    AcquireSRWLockExclusive(&g_lock);
    uint32_t pressed = p.buttons & ~g_last;
    if (!g_open) {
        g_after &= p.buttons;
        hide = g_after;
    } else {
        g_carried &= p.buttons;
        // Le menu pause, ou un téléphone qu'on ne voit plus : la manette est au jeu.
        if (!phone_paused() && now - screen_count().drawn_at < 600) {
            hide = p.buttons & kMine & ~g_carried;
            static const struct { uint32_t button; Ask ask; } keys[] = {
                {kDown, Ask::Next}, {kUp, Ask::Previous}, {kA, Ask::Pause}, {kX, Ask::Mute}, {kY, Ask::Like}, {kR1, Ask::NextTab}, {kL1, Ask::PreviousTab}, {kB, Ask::Close}, {kMenu, Ask::Close},
            };
            for (const auto& k : keys)
                if (pressed & k.button) asked[count++] = k.ask;
            // Gardés enfoncés : le volume continue, une liste défile. Une vidéo ou un onglet, non : un appui, un changement.
            View view = web_view();
            uint32_t held = p.buttons & ~g_carried, side = held & (kLeft | kRight), list = view == View::List || view == View::Chat ? held & (kUp | kDown) : 0;
            if (pressed & (side | list)) g_again = now + 400;
            if (side && ((pressed & side) || now >= g_again)) {
                if (!(pressed & side)) g_again = now + 120;
                asked[count++] = side & kRight ? Ask::Louder : Ask::Quieter;
            } else if (list && !(pressed & list) && now >= g_again) {
                g_again = now + 110;
                asked[count++] = list & kDown ? Ask::Next : Ask::Previous;
            }
        }
    }
    g_last = p.buttons;
    ReleaseSRWLockExclusive(&g_lock);
    for (int i = 0; i < count; ++i) tiktok_do(asked[i]);
    return hide;
}

// ---- la place de GameInputCreate dans le jeu ------------------------------------------------

using Create = HRESULT(WINAPI*)(void**);
void* volatile* g_place = nullptr;
Create g_before = nullptr;     // qui y était
void* g_before_input = nullptr;  // son IGameInput
bool g_before_tequila = true;  // c'est Tequila, pas un autre mod
bool g_mine = false;

void** table_of(void* object) { return *static_cast<void***>(object); }

// Le jeu garde sa table d'origine : on y cherche « GameInput.dll », puis la ligne qui la nomme. D'abord là où elle doit être, en lecture seule ;
// sinon dans le reste.
void* volatile* find_place(DWORD protections) {
    struct Region { const uint8_t *from, *to; };
    std::vector<Region> regions;
    auto base = reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr));
    MEMORY_BASIC_INFORMATION m;
    size_t size = 0;
    for (const uint8_t* at = base; VirtualQuery(at, &m, sizeof m) && m.AllocationBase == base; at = static_cast<uint8_t*>(m.BaseAddress) + m.RegionSize) {
        size = size_t(static_cast<uint8_t*>(m.BaseAddress) + m.RegionSize - base);
        if (m.State == MEM_COMMIT && (m.Protect & protections) && !(m.Protect & PAGE_GUARD)) regions.push_back({static_cast<uint8_t*>(m.BaseAddress), static_cast<uint8_t*>(m.BaseAddress) + m.RegionSize});
    }
    auto readable = [&](uint64_t rva, size_t bytes) {
        MEMORY_BASIC_INFORMATION q;
        return rva + bytes <= size && VirtualQuery(base + rva, &q, sizeof q) && q.State == MEM_COMMIT && !(q.Protect & (PAGE_NOACCESS | PAGE_GUARD)) &&
               base + rva + bytes <= static_cast<uint8_t*>(q.BaseAddress) + q.RegionSize;
    };
    constexpr char name[] = "gameinput.dll";
    for (const Region& r : regions) {
        for (const uint8_t* at = r.from; at + sizeof name <= r.to; ++at) {
            at = static_cast<const uint8_t*>(memchr(at, '.', size_t(r.to - at)));  // un point : bien plus rare qu'un G
            if (!at) break;
            const uint8_t* start = at - 9;
            if (start < r.from || start + sizeof name > r.to || _stricmp(reinterpret_cast<const char*>(start), name) != 0) continue;
            uint32_t rva = uint32_t(start - base);
            for (const Region& s : regions) {
                for (const uint8_t* p = s.from + 12; p + 8 <= s.to; p += 4) {
                    if (*reinterpret_cast<const uint32_t*>(p) != rva) continue;
                    uint32_t names = *reinterpret_cast<const uint32_t*>(p - 12), places = *reinterpret_cast<const uint32_t*>(p + 4);
                    if (!names || !places || names % 8 || places % 8 || names >= size || places >= size) continue;
                    for (uint32_t i = 0; i < 64 && readable(uint64_t(names) + 8 * i, 8) && readable(uint64_t(places) + 8 * i, 8); ++i) {
                        uint64_t n = *reinterpret_cast<const uint64_t*>(base + names + 8 * i);
                        if (n == 0) break;
                        if (n == (1ull << 63 | 1)) return reinterpret_cast<void* volatile*>(const_cast<uint8_t*>(base + places + 8 * i));
                    }
                }
            }
        }
    }
    return nullptr;
}

bool in_code(const void* at) {
    MEMORY_BASIC_INFORMATION m;
    return at && VirtualQuery(at, &m, sizeof m) && m.State == MEM_COMMIT && (m.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));
}

HRESULT WINAPI my_create(void** out);

// Celui qui occupe la place, et son IGameInput. (Il peut changer en cours de partie : un autre mod.)
bool know_before() {
    void* there = *g_place;
    if (there == reinterpret_cast<void*>(&my_create)) return g_before_input != nullptr;
    if (!in_code(there)) return false;
    if (reinterpret_cast<Create>(there) == g_before) return g_before_input != nullptr;
    g_before = reinterpret_cast<Create>(there);
    g_before_input = nullptr;
    if (FAILED(g_before(&g_before_input)) || !g_before_input) {
        g_before_input = nullptr;
        g_place = nullptr;
        return false;
    }
    HMODULE owner = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<const wchar_t*>(there), &owner);
    g_before_tequila = owner && owner == GetModuleHandleW(L"tequila_native.dll");
    logf("Manette : lue avec %s", g_before_tequila ? "Tequila (Xbox, PlayStation et autres)" : "un autre mod");
    return true;
}

void set_place(void* value) {
    DWORD old;
    if (!VirtualProtect(const_cast<void**>(g_place), sizeof(void*), PAGE_READWRITE, &old)) return;
    InterlockedExchangePointer(g_place, value);
    VirtualProtect(const_cast<void**>(g_place), sizeof(void*), old, &old);
}

using Current = HRESULT(WINAPI*)(void*, uint32_t, void*, void**);
using State = bool(WINAPI*)(void*, Pad*);
using Count = ULONG(WINAPI*)(void*);

bool read_pad(void* reading, Pad& p) { return reinterpret_cast<State>(table_of(reading)[22])(reading, &p); }
void let_go(void* object) { reinterpret_cast<Count>(table_of(object)[2])(object); }

// Tout ce qu'on ne change pas va à l'objet d'avant.
using Any = uint64_t(WINAPI*)(void*, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);

struct Reading {
    void** table;
    std::atomic<ULONG> count;
    void* inside;
    Pad pad;
};
template <int N>
uint64_t WINAPI reading_other(Reading* self, uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f, uint64_t g) {
    return reinterpret_cast<Any>(table_of(self->inside)[N])(self->inside, a, b, c, d, e, f, g);
}
ULONG WINAPI reading_keep(Reading* self) { return ++self->count; }
ULONG WINAPI reading_drop(Reading* self) {
    ULONG left = --self->count;
    if (left == 0) {
        let_go(self->inside);
        delete self;
    }
    return left;
}
bool WINAPI reading_pad(Reading* self, Pad* out) {
    if (!out) return false;
    *out = self->pad;
    return true;
}
template <int N> void* reading_entry() {
    if constexpr (N == 1) return reinterpret_cast<void*>(&reading_keep);
    else if constexpr (N == 2) return reinterpret_cast<void*>(&reading_drop);
    else if constexpr (N == 22) return reinterpret_cast<void*>(&reading_pad);
    else return reinterpret_cast<void*>(&reading_other<N>);
}

struct Input { void** table; };
template <int N>
uint64_t WINAPI input_other(Input*, uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f, uint64_t g) {
    return reinterpret_cast<Any>(table_of(g_before_input)[N])(g_before_input, a, b, c, d, e, f, g);
}
ULONG WINAPI input_count(Input*) { return 1; }

void* g_reading_table[25];

HRESULT WINAPI input_current(Input*, uint32_t kind, void* device, void** out) {
    if (!out) return E_POINTER;
    *out = nullptr;
    if (!(kind & kGamepad)) {
        // Clavier : Tequila garde sa propre lecture quand on ne dit rien. Un autre mod, lui, doit être entendu.
        return g_before_tequila ? kNoReading : reinterpret_cast<Current>(table_of(g_before_input)[4])(g_before_input, kind, device, out);
    }
    void* inside = nullptr;
    HRESULT h = reinterpret_cast<Current>(table_of(g_before_input)[4])(g_before_input, kind, device, &inside);
    if (FAILED(h) || !inside) return FAILED(h) ? h : kNoReading;
    Pad p{};
    if (!read_pad(inside, p)) {
        *out = inside;
        return h;
    }
    uint32_t hide = on_pad(p);
    if (!hide) {
        if (!g_before_tequila) {
            *out = inside;
            return h;
        }
        let_go(inside);
        return kNoReading;
    }
    p.buttons &= ~hide;
    *out = new Reading{g_reading_table, 1, inside, p};
    return S_OK;
}

template <int N> void* input_entry() {
    if constexpr (N == 1 || N == 2) return reinterpret_cast<void*>(&input_count);
    else if constexpr (N == 4) return reinterpret_cast<void*>(&input_current);
    else return reinterpret_cast<void*>(&input_other<N>);
}
void* g_input_table[22];
Input g_input{g_input_table};

template <int... N> void fill_readings(std::integer_sequence<int, N...>) { ((g_reading_table[N] = reading_entry<N>()), ...); }
template <int... N> void fill_inputs(std::integer_sequence<int, N...>) { ((g_input_table[N] = input_entry<N>()), ...); }

HRESULT WINAPI my_create(void** out) {
    if (!out) return E_POINTER;
    *out = &g_input;
    return S_OK;
}

// ---- sans Tequila Native : XInput, sans rien cacher au jeu --------------------------------------

struct XState { DWORD packet; uint16_t buttons; uint8_t lt, rt; int16_t lx, ly, rx, ry; };
using XGet = DWORD(WINAPI*)(DWORD, XState*);
XGet g_xinput = nullptr;

bool read_xinput(Pad& p) {
    static double look_at[4];
    for (DWORD i = 0; i < 4; ++i) {
        XState s{};
        if (clock_ms() < look_at[i]) continue;
        if (g_xinput(i, &s) != 0) {
            look_at[i] = clock_ms() + 3000;  // (une place vide coûte cher à demander)
            continue;
        }
        static const struct { uint16_t x; uint32_t ours; } bits[] = {{0x10, kMenu}, {0x1000, kA}, {0x2000, kB}, {0x4000, kX}, {0x8000, kY},
                                                                      {0x1, kUp}, {0x2, kDown}, {0x4, kLeft}, {0x8, kRight}, {0x100, kL1}, {0x200, kR1}};
        for (const auto& b : bits)
            if (s.buttons & b.x) p.buttons |= b.ours;
        p.left_x = s.lx / 32767.f, p.left_y = s.ly / 32767.f, p.right_x = s.rx / 32767.f, p.right_y = s.ry / 32767.f;
        p.left_trigger = s.lt / 255.f, p.right_trigger = s.rt / 255.f;
        return true;
    }
    return false;
}

}  // namespace

bool pad_in_use() { return clock_ms() - g_used < 5000; }

void pad_take(bool open) {
    AcquireSRWLockExclusive(&g_lock);
    if (open && !g_open) {
        g_carried = g_last;
        g_after = 0;
    } else if (!open && g_open) {
        g_after = g_last & kMine & ~g_carried;
        g_closed = clock_ms();
    }
    g_open = open;
    ReleaseSRWLockExclusive(&g_lock);
}

void pad_tick(bool out, bool open) {
    static bool looked = false;
    if (g_config.pad && out && !looked) {
        looked = true;
        fill_readings(std::make_integer_sequence<int, 25>{});
        fill_inputs(std::make_integer_sequence<int, 22>{});
        for (DWORD protections : {PAGE_READONLY, PAGE_READWRITE | PAGE_WRITECOPY, PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE})
            if (!g_place) g_place = find_place(protections);
        if (g_place && !in_code(*g_place)) g_place = nullptr;
        if (!g_place || !know_before()) {
            g_place = nullptr;
            g_xinput = function<XGet>(system_library(L"xinput1_4.dll"), "XInputGetState");
            logf("Manette : %s", g_xinput ? "lue avec XInput ; le jeu voit aussi les boutons" : "indisponible");
        }
    }
    if (!looked) return;
    bool wanted = g_config.pad;
    if (g_place) {
        if (g_mine) {
            AcquireSRWLockExclusive(&g_lock);
            bool held = g_after != 0;
            ReleaseSRWLockExclusive(&g_lock);
            double since = clock_ms() - g_closed;
            if (!open && ((!held && since > 150) || since > 5000)) {
                // (Si un autre mod s'est mis devant nous entre-temps, on reste : tout passe déjà tel quel.)
                if (*g_place == reinterpret_cast<void*>(&my_create)) {
                    set_place(reinterpret_cast<void*>(g_before));
                    g_mine = false;
                }
            }
            return;  // le jeu nous lit la manette lui-même, à chaque image
        }
        if (!wanted || !(out || open) || !know_before()) return;
        void* reading = nullptr;
        Pad p{};
        if (SUCCEEDED(reinterpret_cast<Current>(table_of(g_before_input)[4])(g_before_input, kGamepad, nullptr, &reading)) && reading) {
            if (read_pad(reading, p)) on_pad(p);
            let_go(reading);
        }
        if (open && pad_in_use()) {
            set_place(reinterpret_cast<void*>(&my_create));
            g_mine = *g_place == reinterpret_cast<void*>(&my_create);
        }
    } else if (wanted && g_xinput && (out || open)) {
        Pad p{};
        if (read_xinput(p)) on_pad(p);
    }
}
