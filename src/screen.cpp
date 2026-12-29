// L'écran du téléphone : une texture de 512x1024 que le jeu redessine à chaque image.
//
// Quand le jeu a fini de la dessiner, il la rend lisible par une « barrière ». Juste avant, on copie notre image dessus : le modèle 3D du
// téléphone lit donc toujours la nôtre. Aucune texture partagée entre deux API : l'image arrive par la mémoire du processeur, dans un tampon D3D12.
//
// Le mod d'origine prenait pour l'écran la dernière cible « en hauteur » vue, or le jeu en a une autre (320x1280) à chaque image : il passait de
// l'une à l'autre sans arrêt, et l'image n'arrivait jamais. Ici on ne retient rien : chaque texture est jugée sur sa forme, une hauteur double de
// sa largeur, au moment où elle est finie.
#include "common.hpp"

#include "plane.hpp"

#include <d3d12.h>
#include <emmintrin.h>
#include <psapi.h>

#include <cstring>
#include <initializer_list>
#include <vector>

namespace {

const GUID kDevice = {0x189819f1, 0x1db6, 0x4b57, {0xbe, 0x54, 0x18, 0x21, 0x33, 0x9b, 0x85, 0xf7}};
const GUID kDevice4 = {0xe865df17, 0xa9ee, 0x46f9, {0xa4, 0x63, 0x30, 0x98, 0x31, 0x5a, 0xa2, 0xe5}};
const GUID kQueue = {0x0ec870a6, 0x5d7e, 0x4c22, {0x8c, 0xfc, 0x5b, 0xaa, 0xe0, 0x76, 0x16, 0xed}};
const GUID kList = {0x5b160d0f, 0xac1b, 0x4185, {0x8b, 0xa8, 0xb3, 0xae, 0x42, 0xa5, 0xa4, 0x55}};
const GUID kList7 = {0xdd171223, 0x8b61, 0x4769, {0x90, 0xe3, 0x16, 0x0c, 0xcd, 0xe4, 0xe2, 0xc1}};
const GUID kResource = {0x696442be, 0xa72e, 0x4059, {0xbc, 0x79, 0x5b, 0x5c, 0x98, 0x04, 0x0f, 0xad}};

// Ce que les en-têtes de MinGW n'ont pas : les barrières « enhanced » (ID3D12GraphicsCommandList7::Barrier).
struct TextureBarrier {
    uint32_t sync_before, sync_after, access_before, access_after, layout_before, layout_after;
    ID3D12Resource* resource;
    uint32_t range[6];
    uint32_t flags;
};
static_assert(sizeof(TextureBarrier) == 64 && offsetof(TextureBarrier, resource) == 24);
struct BarrierGroup {
    uint32_t type, count;  // type 1 : des textures
    const void* barriers;
};
enum : uint32_t {
    kLayoutTarget = 2, kLayoutCopySource = 7, kLayoutCopyDest = 8,
    kSyncTarget = 0x40, kSyncCopy = 0x200,
    kAccessTarget = 0x8, kAccessCopyDest = 0x400, kAccessCopySource = 0x800,
};

void** table_of(void* object) { return *static_cast<void***>(object); }

D3D12_RESOURCE_DESC desc_of(ID3D12Resource* resource) {
    // (Rend une structure : les en-têtes de MinGW ne suivent pas ici la convention de Windows, on appelle donc la table.)
    D3D12_RESOURCE_DESC desc{};
    reinterpret_cast<D3D12_RESOURCE_DESC*(STDMETHODCALLTYPE*)(ID3D12Resource*, D3D12_RESOURCE_DESC*)>(table_of(resource)[10])(resource, &desc);
    return desc;
}

// ---- images prêtes à copier ---------------------------------------------------------

constexpr int kSlots = 12, kTargets = 4;
constexpr double kInFlight = 150;  // une image copiée il y a moins longtemps est peut-être encore lue par la carte graphique

struct Slot {
    ID3D12Resource* buffer;
    uint8_t* memory;
    std::atomic<double> used;
};
struct Target {
    uint32_t width, height, pitch;
    DXGI_FORMAT format;
    Slot slots[kSlots];
    std::atomic<int> ready;       // -1 : pas encore d'image
    std::atomic<double> seen;     // dernière fois que le jeu a dessiné une telle texture
    std::atomic<uint64_t> serial; // image qu'elle contient
};
std::atomic<Target*> g_targets[kTargets];

struct Wanted { ID3D12Device* device; uint32_t width, height; DXGI_FORMAT format; };
SRWLOCK g_want_lock = SRWLOCK_INIT;
Wanted g_wanted{};

SRWLOCK g_picture_lock = SRWLOCK_INIT;
std::vector<uint8_t>* g_pixels = nullptr;  // BGRA, lignes serrées
uint32_t g_width = 0, g_height = 0;
std::atomic<uint64_t> g_serial{0};
HANDLE g_wake = nullptr;

std::atomic<bool> g_watch{false}, g_show{false};
std::atomic<uint32_t> g_drawn{0}, g_painted{0}, g_pictures{0};
std::atomic<double> g_drawn_at{0};

bool rgba(DXGI_FORMAT f) { return f >= DXGI_FORMAT_R8G8B8A8_TYPELESS && f <= DXGI_FORMAT_R8G8B8A8_UNORM_SRGB; }
bool bgra(DXGI_FORMAT f) { return f == DXGI_FORMAT_B8G8R8A8_UNORM || f == DXGI_FORMAT_B8G8R8A8_TYPELESS || f == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB; }

bool is_phone(const D3D12_RESOURCE_DESC& d) {
    return d.Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE2D && d.Height == 2 * d.Width && d.Width >= 256 && d.Width <= 2048 && d.DepthOrArraySize == 1 &&
           d.SampleDesc.Count == 1 && (rgba(d.Format) || bgra(d.Format));
}

// Le jeu fait d'autres textures de cette forme, une fois pour toutes (vêtements, affiches). L'écran du téléphone, lui, est refait à chaque image :
// on n'y touche qu'après l'avoir vu finir plusieurs images de suite.
struct Seen {
    std::atomic<ID3D12Resource*> what;
    std::atomic<double> at;
    std::atomic<int> times;
};
Seen g_seen[8];
bool every_frame(ID3D12Resource* screen, double now) {
    Seen* spare = nullptr;
    double oldest = now;
    for (Seen& s : g_seen) {
        double at = s.at.load(std::memory_order_relaxed);
        if (s.what.load(std::memory_order_relaxed) == screen) {
            if (now - at > 500) s.times.store(0, std::memory_order_relaxed);
            if (now - at > 4) {  // une autre image que la dernière fois
                s.times.fetch_add(1, std::memory_order_relaxed);
                s.at.store(now, std::memory_order_relaxed);
            }
            return s.times.load(std::memory_order_relaxed) >= 6;
        }
        if (at < oldest) { oldest = at; spare = &s; }
    }
    if (spare) {
        spare->what.store(screen, std::memory_order_relaxed);
        spare->times.store(1, std::memory_order_relaxed);
        spare->at.store(now, std::memory_order_relaxed);
    }
    return false;
}

Target* target_for(const D3D12_RESOURCE_DESC& d) {
    for (auto& t : g_targets) {
        Target* target = t.load(std::memory_order_acquire);
        if (target && target->width == d.Width && target->height == d.Height && target->format == d.Format) return target;
    }
    return nullptr;
}

void want(ID3D12Resource* screen, const D3D12_RESOURCE_DESC& d) {
    if (!TryAcquireSRWLockExclusive(&g_want_lock)) return;
    if (!g_wanted.device && SUCCEEDED(screen->GetDevice(kDevice, reinterpret_cast<void**>(&g_wanted.device)))) {
        g_wanted.width = uint32_t(d.Width);
        g_wanted.height = d.Height;
        g_wanted.format = d.Format;
        SetEvent(g_wake);
    }
    ReleaseSRWLockExclusive(&g_want_lock);
}

// Le jeu vient de finir une texture : l'écran du téléphone, son interface, ou autre chose qui ne nous regarde pas.
void finished(void* list, ID3D12Resource* screen, const Turn& turn) {
    if (!screen) return;
    D3D12_RESOURCE_DESC desc = desc_of(screen);
    if (!is_phone(desc)) return plane_finished(static_cast<ID3D12GraphicsCommandList*>(list), screen, desc, turn);
    double now = clock_ms();
    if (!every_frame(screen, now)) return;
    g_drawn.fetch_add(1, std::memory_order_relaxed);
    g_drawn_at.store(now, std::memory_order_relaxed);
    Target* target = target_for(desc);
    if (!target) return want(screen, desc);
    target->seen.store(now, std::memory_order_relaxed);
    if (target->serial.load(std::memory_order_relaxed) != g_serial.load(std::memory_order_relaxed)) SetEvent(g_wake);  // en retard : elle dormait
    int ready = target->ready.load(std::memory_order_acquire);
    if (ready < 0 || !g_show.load(std::memory_order_acquire)) return;
    Slot& slot = target->slots[ready];
    slot.used.store(now, std::memory_order_release);
    turn(false, true);
    D3D12_TEXTURE_COPY_LOCATION to{}, from{};
    to.pResource = screen;
    to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    from.pResource = slot.buffer;
    from.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    from.PlacedFootprint.Footprint = {target->format, target->width, target->height, 1, target->pitch};
    static_cast<ID3D12GraphicsCommandList*>(list)->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
    turn(false, false);
    g_painted.fetch_add(1, std::memory_order_relaxed);
}

// ---- nos fonctions à la place de celles de Direct3D ------------------------------------
//
// Les listes de commandes ont chacune leur propre table de fonctions : on les modifie une par une, et on retient pour chaque table ce qui y était.

enum Hook { kCreateList, kCreateList1, kExecute, kClose, kReset, kLegacy, kEnhanced, kHooks };
constexpr int kPlace[kHooks] = {12, 51, 10, 9, 10, 26, 80};
extern void* const kOurs[kHooks];

struct Table {
    std::atomic<void**> at;
    std::atomic<void*> before[kHooks];
};
constexpr size_t kTables = 8192;
Table g_tables[kTables];
size_t g_table_count = 0;
std::atomic<void*> g_usual[kHooks];  // la première vue, au cas où
SRWLOCK g_table_lock = SRWLOCK_INIT;

size_t start_of(void** table) { return size_t((uint64_t(reinterpret_cast<uintptr_t>(table)) >> 3) * 0x9E3779B97F4A7C15ull >> 51); }

Table* find(void** table) {
    for (size_t i = start_of(table), n = 0; n < kTables; ++n, i = (i + 1) % kTables) {
        void** there = g_tables[i].at.load(std::memory_order_acquire);
        if (there == table) return &g_tables[i];
        if (!there) return nullptr;
    }
    return nullptr;
}

template <class F>
F before(void* object, Hook hook) {
    Table* t = find(table_of(object));
    void* f = t ? t->before[hook].load(std::memory_order_relaxed) : nullptr;
    return reinterpret_cast<F>(f ? f : g_usual[hook].load(std::memory_order_relaxed));
}

bool write_place(void** place, void* value) {
    MEMORY_BASIC_INFORMATION m{};
    VirtualQuery(place, &m, sizeof m);
    bool writable = (m.Protect & (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0;
    DWORD old = 0;
    if (!writable && !VirtualProtect(place, sizeof(void*), PAGE_READWRITE, &old)) return false;
    InterlockedExchangePointer(place, value);
    if (!writable) VirtualProtect(place, sizeof(void*), old, &old);
    return true;
}

bool patch(void** table, std::initializer_list<Hook> hooks) {
    bool done = true;
    AcquireSRWLockExclusive(&g_table_lock);
    Table* t = find(table);
    bool fresh = !t;
    if (fresh && g_table_count < kTables * 3 / 4) {
        size_t i = start_of(table);
        while (g_tables[i].at.load(std::memory_order_relaxed)) i = (i + 1) % kTables;
        t = &g_tables[i];
        ++g_table_count;
    }
    if (t) {
        for (Hook h : hooks) {
            void* there = table[kPlace[h]];
            if (there != kOurs[h]) {
                t->before[h].store(there, std::memory_order_relaxed);
                void* none = nullptr;
                g_usual[h].compare_exchange_strong(none, there);
            } else if (!t->before[h].load(std::memory_order_relaxed)) {
                t->before[h].store(g_usual[h].load(), std::memory_order_relaxed);
            }
        }
        if (fresh) t->at.store(table, std::memory_order_release);
        for (Hook h : hooks)
            if (table[kPlace[h]] != kOurs[h]) done &= write_place(&table[kPlace[h]], kOurs[h]);
    }
    ReleaseSRWLockExclusive(&g_table_lock);
    return t && done;
}

// Tout ce qu'on a mis dans cette table y est encore.
bool intact(void** table) {
    Table* t = find(table);
    if (!t) return false;
    for (Hook h : {kClose, kReset, kLegacy, kEnhanced})
        if (t->before[h].load(std::memory_order_relaxed) && table[kPlace[h]] != kOurs[h]) return false;
    return true;
}

std::atomic<uint32_t> g_lists{0};
void follow_list(IUnknown* made) {
    if (intact(table_of(made))) return;
    IUnknown* list = nullptr;
    bool good = false;
    if (SUCCEEDED(made->QueryInterface(kList7, reinterpret_cast<void**>(&list)))) good = patch(table_of(list), {kClose, kReset, kLegacy, kEnhanced});
    else if (SUCCEEDED(made->QueryInterface(kList, reinterpret_cast<void**>(&list)))) good = patch(table_of(list), {kClose, kReset, kLegacy});
    if (list) list->Release();
    if (good && g_lists.fetch_add(1, std::memory_order_relaxed) == 0) logf("Direct3D 12 : premières listes de dessin suivies");
}

using CreateList = HRESULT(STDMETHODCALLTYPE*)(void*, UINT, int, void*, void*, REFIID, void**);
HRESULT STDMETHODCALLTYPE on_create_list(void* device, UINT node, int type, void* allocator, void* state, REFIID iid, void** out) {
    HRESULT made = before<CreateList>(device, kCreateList)(device, node, type, allocator, state, iid, out);
    if (SUCCEEDED(made) && type == D3D12_COMMAND_LIST_TYPE_DIRECT && out && *out) follow_list(static_cast<IUnknown*>(*out));
    return made;
}

using CreateList1 = HRESULT(STDMETHODCALLTYPE*)(void*, UINT, int, UINT, REFIID, void**);
HRESULT STDMETHODCALLTYPE on_create_list1(void* device, UINT node, int type, UINT flags, REFIID iid, void** out) {
    HRESULT made = before<CreateList1>(device, kCreateList1)(device, node, type, flags, iid, out);
    if (SUCCEEDED(made) && type == D3D12_COMMAND_LIST_TYPE_DIRECT && out && *out) follow_list(static_cast<IUnknown*>(*out));
    return made;
}

// Seulement quand TikTok.asi a été chargé tard : les listes du jeu existent déjà, on les découvre quand elles partent.
using Execute = void(STDMETHODCALLTYPE*)(void*, UINT, ID3D12CommandList* const*);
void STDMETHODCALLTYPE on_execute(void* queue, UINT count, ID3D12CommandList* const* lists) {
    for (UINT i = 0; lists && i < count; ++i)
        if (lists[i] && !intact(table_of(lists[i])) && lists[i]->GetType() == D3D12_COMMAND_LIST_TYPE_DIRECT) follow_list(lists[i]);
    before<Execute>(queue, kExecute)(queue, count, lists);
}

// Windows peut changer ou refaire la table d'une liste quand elle se ferme ou repart de zéro.
using Close = HRESULT(STDMETHODCALLTYPE*)(void*);
HRESULT STDMETHODCALLTYPE on_close(void* list) {
    HRESULT done = before<Close>(list, kClose)(list);
    if (!intact(table_of(list))) follow_list(static_cast<IUnknown*>(list));
    return done;
}
using Reset = HRESULT(STDMETHODCALLTYPE*)(void*, void*, void*);
HRESULT STDMETHODCALLTYPE on_reset(void* list, void* allocator, void* state) {
    HRESULT done = before<Reset>(list, kReset)(list, allocator, state);
    if (!intact(table_of(list))) follow_list(static_cast<IUnknown*>(list));
    return done;
}

// Une texture passe de « on y dessine » à « on la copie » (`reads` : depuis elle), et retour.
template <class F>
Turn turn_with(const F& f) { return {[](const void* self, bool reads, bool open) { (*static_cast<const F*>(self))(reads, open); }, &f}; }

using Enhanced = void(STDMETHODCALLTYPE*)(void*, UINT32, const BarrierGroup*);
void STDMETHODCALLTYPE on_enhanced(void* list, UINT32 count, const BarrierGroup* groups) {
    auto original = before<Enhanced>(list, kEnhanced);
    if (g_watch.load(std::memory_order_relaxed)) {
        for (UINT32 g = 0; groups && g < count; ++g) {
            if (groups[g].type != 1) continue;
            auto* b = static_cast<const TextureBarrier*>(groups[g].barriers);
            for (uint32_t i = 0; b && i < groups[g].count; ++i) {
                if (b[i].layout_before != kLayoutTarget || b[i].layout_after == kLayoutTarget) continue;
                auto turn = [&](bool reads, bool open) {
                    uint32_t access = reads ? kAccessCopySource : kAccessCopyDest, layout = reads ? kLayoutCopySource : kLayoutCopyDest;
                    TextureBarrier to{};
                    to.sync_before = open ? kSyncTarget : kSyncCopy;
                    to.sync_after = open ? kSyncCopy : kSyncTarget;
                    to.access_before = open ? kAccessTarget : access;
                    to.access_after = open ? access : kAccessTarget;
                    to.layout_before = open ? kLayoutTarget : layout;
                    to.layout_after = open ? layout : kLayoutTarget;
                    to.resource = b[i].resource;
                    to.range[0] = UINT32_MAX;  // toute la texture
                    BarrierGroup one{1, 1, &to};
                    original(list, 1, &one);
                };
                finished(list, b[i].resource, turn_with(turn));
            }
        }
    }
    original(list, count, groups);
}

using Legacy = void(STDMETHODCALLTYPE*)(void*, UINT, const D3D12_RESOURCE_BARRIER*);
void STDMETHODCALLTYPE on_legacy(void* list, UINT count, const D3D12_RESOURCE_BARRIER* barriers) {
    auto original = before<Legacy>(list, kLegacy);
    if (g_watch.load(std::memory_order_relaxed)) {
        for (UINT i = 0; barriers && i < count; ++i) {
            const D3D12_RESOURCE_BARRIER& b = barriers[i];
            if (b.Type != D3D12_RESOURCE_BARRIER_TYPE_TRANSITION || (b.Flags & D3D12_RESOURCE_BARRIER_FLAG_END_ONLY) ||
                b.Transition.StateBefore != D3D12_RESOURCE_STATE_RENDER_TARGET || b.Transition.StateAfter == D3D12_RESOURCE_STATE_RENDER_TARGET)
                continue;
            auto turn = [&](bool reads, bool open) {
                D3D12_RESOURCE_STATES copy = reads ? D3D12_RESOURCE_STATE_COPY_SOURCE : D3D12_RESOURCE_STATE_COPY_DEST;
                D3D12_RESOURCE_BARRIER to{};
                to.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
                to.Transition.pResource = b.Transition.pResource;
                to.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
                to.Transition.StateBefore = open ? D3D12_RESOURCE_STATE_RENDER_TARGET : copy;
                to.Transition.StateAfter = open ? copy : D3D12_RESOURCE_STATE_RENDER_TARGET;
                original(list, 1, &to);
            };
            finished(list, b.Transition.pResource, turn_with(turn));
        }
    }
    original(list, count, barriers);
}

void* const kOurs[kHooks] = {
    reinterpret_cast<void*>(&on_create_list), reinterpret_cast<void*>(&on_create_list1), reinterpret_cast<void*>(&on_execute),
    reinterpret_cast<void*>(&on_close),       reinterpret_cast<void*>(&on_reset),        reinterpret_cast<void*>(&on_legacy),
    reinterpret_cast<void*>(&on_enhanced),
};

// ---- le périphérique de Tequila ----------------------------------------------------------

using CreateDevice = HRESULT(WINAPI*)(IUnknown*, int, REFIID, void**);
CreateDevice g_create = nullptr;
std::atomic<bool> g_intercepted{false}, g_ready{false};
bool g_late = false;  // Direct3D 12 était déjà en marche quand on est arrivé
double g_since = 0;

void follow_device(IUnknown* made) {
    IUnknown* device = nullptr;
    bool good = false;
    if (SUCCEEDED(made->QueryInterface(kDevice4, reinterpret_cast<void**>(&device)))) good = patch(table_of(device), {kCreateList, kCreateList1});
    else if (SUCCEEDED(made->QueryInterface(kDevice, reinterpret_cast<void**>(&device)))) good = patch(table_of(device), {kCreateList});
    if (device) device->Release();
    if (good && !g_ready.exchange(true)) logf("Direct3D 12 : branché sur le périphérique de Tequila");
    if (!good) logf("Direct3D 12 : périphérique non reconnu");
}

HRESULT WINAPI on_create_device(IUnknown* adapter, int level, REFIID iid, void** device) {
    HRESULT made = g_create(adapter, level, iid, device);
    if (SUCCEEDED(made) && device && *device) follow_device(static_cast<IUnknown*>(*device));
    return made;
}

// Les modules de Tequila (tequila_native.dll en mode Native, tequila.exe en Classic), pas ceux de Windows ni des autres mods.
bool is_tequilas(const wchar_t* name) { return _wcsicmp(name, L"tequila_native.dll") == 0 || _wcsicmp(name, L"tequila.exe") == 0; }

// Chargé tard : tous les périphériques et toutes les files partagent leurs tables, on en demande donc pour modifier celles du jeu.
void follow_running() {
    IUnknown* made = nullptr;
    HRESULT h = g_create ? g_create(nullptr, D3D_FEATURE_LEVEL_12_0, kDevice, reinterpret_cast<void**>(&made)) : E_NOTIMPL;
    if (FAILED(h) || !made) return logf("Direct3D 12 : pas de périphérique (%08lx)", (unsigned long)h);
    auto* device = static_cast<ID3D12Device*>(made);
    D3D12_COMMAND_QUEUE_DESC desc{};
    desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    ID3D12CommandQueue* queue = nullptr;
    if (SUCCEEDED(device->CreateCommandQueue(&desc, kQueue, reinterpret_cast<void**>(&queue)))) {
        patch(table_of(queue), {kExecute});
        queue->Release();
    }
    follow_device(device);
    device->Release();
}

// ---- le fil « images » -------------------------------------------------------------------

Target* make_target(const Wanted& w) {
    auto* target = new Target{};
    target->width = w.width;
    target->height = w.height;
    target->format = w.format;
    target->pitch = (w.width * 4 + 255) & ~255u;
    target->ready = -1;
    target->seen = clock_ms();
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = uint64_t(target->pitch) * w.height;
    desc.Height = desc.DepthOrArraySize = desc.MipLevels = 1;
    desc.SampleDesc.Count = 1;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    for (Slot& slot : target->slots) {
        HRESULT h = w.device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, kResource, reinterpret_cast<void**>(&slot.buffer));
        D3D12_RANGE nothing{0, 0};
        if (SUCCEEDED(h)) h = slot.buffer->Map(0, &nothing, reinterpret_cast<void**>(&slot.memory));
        if (FAILED(h)) {
            logf("Écran du téléphone : pas de mémoire (%08lx)", (unsigned long)h);
            for (Slot& s : target->slots)
                if (s.buffer) s.buffer->Release();
            delete target;
            return nullptr;
        }
    }
    return target;
}

// Une ligne de BGRA vers le format de la texture. (La mémoire d'arrivée est lente à lire : on n'y fait qu'écrire, dans l'ordre.)
void put_row(uint8_t* to, const uint8_t* from, uint32_t width, bool swap) {
    const __m128i alpha = _mm_set1_epi32(int(0xff000000)), green = _mm_set1_epi32(0x0000ff00), low = _mm_set1_epi32(0x000000ff);
    uint32_t x = 0;
    for (; x + 4 <= width; x += 4) {
        __m128i p = _mm_loadu_si128(reinterpret_cast<const __m128i*>(from + 4 * x));
        if (swap)
            p = _mm_or_si128(_mm_and_si128(p, green), _mm_or_si128(_mm_and_si128(_mm_srli_epi32(p, 16), low), _mm_slli_epi32(_mm_and_si128(p, low), 16)));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(to + 4 * x), _mm_or_si128(p, alpha));
    }
    for (; x < width; ++x) {
        const uint8_t* p = from + 4 * x;
        uint32_t v = swap ? uint32_t(p[2]) | uint32_t(p[1]) << 8 | uint32_t(p[0]) << 16 : uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16;
        v |= 0xff000000u;
        memcpy(to + 4 * x, &v, 4);
    }
}

// Une ligne de l'image, agrandie ou réduite (bilinéaire). Ne sert que si la texture du jeu n'a pas la taille de la page.
void scaled_row(uint8_t* to, uint32_t width, uint32_t height, uint32_t y) {
    float fy = (float(y) + .5f) * float(g_height) / float(height) - .5f;
    fy = fy < 0 ? 0 : fy;
    uint32_t y0 = uint32_t(fy), y1 = y0 + 1 < g_height ? y0 + 1 : y0;
    uint32_t wy = uint32_t((fy - float(y0)) * 256);
    const uint8_t *a = g_pixels->data() + size_t(y0) * g_width * 4, *b = g_pixels->data() + size_t(y1) * g_width * 4;
    for (uint32_t x = 0; x < width; ++x) {
        float fx = (float(x) + .5f) * float(g_width) / float(width) - .5f;
        fx = fx < 0 ? 0 : fx;
        uint32_t x0 = uint32_t(fx), x1 = x0 + 1 < g_width ? x0 + 1 : x0, wx = uint32_t((fx - float(x0)) * 256);
        for (uint32_t c = 0; c < 4; ++c) {
            uint32_t top = a[4 * x0 + c] * (256 - wx) + a[4 * x1 + c] * wx, low = b[4 * x0 + c] * (256 - wx) + b[4 * x1 + c] * wx;
            to[4 * x + c] = uint8_t((top * (256 - wy) + low * wy) >> 16);
        }
    }
}

void fill(Target* target) {
    double now = clock_ms();
    int ready = target->ready.load(std::memory_order_acquire), best = -1;
    double oldest = 0;
    for (int i = 0; i < kSlots; ++i) {
        if (i == ready) continue;
        double used = target->slots[i].used.load(std::memory_order_acquire);
        if (best < 0 || used < oldest) { best = i; oldest = used; }
    }
    if (oldest > 0 && now - oldest < kInFlight) return;  // toutes occupées : on saute cette image, la suivante arrive
    uint8_t* memory = target->slots[best].memory;
    bool swap = rgba(target->format), same = g_width == target->width && g_height == target->height;
    std::vector<uint8_t> row(same ? 0 : size_t(target->width) * 4);
    for (uint32_t y = 0; y < target->height; ++y) {
        const uint8_t* from = g_pixels->data() + size_t(y) * g_width * 4;
        if (!same) {
            scaled_row(row.data(), target->width, target->height, y);
            from = row.data();
        }
        put_row(memory + size_t(y) * target->pitch, from, target->width, swap);
    }
    _mm_sfence();
    target->serial = g_serial.load();
    target->ready.store(best, std::memory_order_release);
}

DWORD WINAPI pictures(void*) {
    for (;;) {
        WaitForSingleObject(g_wake, INFINITE);
        AcquireSRWLockExclusive(&g_want_lock);
        Wanted wanted = g_wanted;
        ReleaseSRWLockExclusive(&g_want_lock);
        if (wanted.device) {
            for (auto& place : g_targets) {
                if (place.load()) continue;
                Target* made = make_target(wanted);
                if (made) {
                    logf("Écran du téléphone trouvé : %ux%u, format %d", wanted.width, wanted.height, int(wanted.format));
                    place.store(made, std::memory_order_release);
                }
                break;
            }
            wanted.device->Release();
            AcquireSRWLockExclusive(&g_want_lock);
            g_wanted.device = nullptr;
            ReleaseSRWLockExclusive(&g_want_lock);
        }
        AcquireSRWLockExclusive(&g_picture_lock);
        for (auto& place : g_targets) {
            Target* target = place.load();
            if (target && g_width && target->serial != g_serial && clock_ms() - target->seen.load() < 3000) fill(target);
        }
        ReleaseSRWLockExclusive(&g_picture_lock);
    }
}

}  // namespace

void screen_start() {
    g_since = clock_ms();
    g_pixels = new std::vector<uint8_t>;
    g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (HANDLE thread = CreateThread(nullptr, 0, pictures, nullptr, 0, nullptr)) CloseHandle(thread);

    HMODULE d3d12 = GetModuleHandleW(L"d3d12.dll");
    if (!d3d12) return;  // on verra plus tard (screen_tick)
    g_create = function<CreateDevice>(d3d12, "D3D12CreateDevice");
    g_late = GetModuleHandleW(L"D3D12Core.dll") != nullptr;
    HMODULE modules[1024];
    DWORD bytes = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), modules, sizeof modules, &bytes)) bytes = 0;
    for (DWORD i = 0; i < bytes / sizeof(HMODULE) && i < 1024; ++i) {
        wchar_t path[1024];
        DWORD size = GetModuleFileNameW(modules[i], path, 1024);
        if (size == 0 || size == 1024) continue;
        const wchar_t* cut = wcsrchr(path, L'\\');
        const wchar_t* name = cut ? cut + 1 : path;
        if (!is_tequilas(name)) continue;
        if (void* was = patch_import(modules[i], "d3d12.dll", "D3D12CreateDevice", reinterpret_cast<void*>(&on_create_device))) {
            g_create = reinterpret_cast<CreateDevice>(was);
            g_intercepted = true;
            logf("Direct3D 12 : création du périphérique suivie dans %s", narrow(name).c_str());
        }
    }
    if (g_late) logf("Direct3D 12 : déjà en marche, TikTok.asi a été chargé tard");
}

// Quand on n'a pas vu Tequila créer son périphérique, on se branche une fois le jeu lancé.
void screen_tick() {
    static bool tried = false;
    if (g_ready || tried) return;
    double waited = clock_ms() - g_since;
    if (waited < (g_late ? 1500 : g_intercepted ? 60000 : 12000) || !GetModuleHandleW(L"D3D12Core.dll")) return;
    tried = true;
    if (!g_create) g_create = function<CreateDevice>(GetModuleHandleW(L"d3d12.dll"), "D3D12CreateDevice");
    follow_running();
}

void screen_watch(bool on) {
    g_watch = on;
    help_look(on);
}
void screen_show(bool on) { g_show = on; }

void screen_picture(const uint8_t* pixels, uint32_t width, uint32_t height, uint32_t pitch) {
    if (!pixels || !width || !height || width > 4096 || height > 4096) return;
    AcquireSRWLockExclusive(&g_picture_lock);
    g_pixels->resize(size_t(width) * height * 4);
    for (uint32_t y = 0; y < height; ++y) memcpy(g_pixels->data() + size_t(y) * width * 4, pixels + size_t(y) * pitch, size_t(width) * 4);
    g_width = width;
    g_height = height;
    ++g_serial;
    ReleaseSRWLockExclusive(&g_picture_lock);
    g_pictures.fetch_add(1, std::memory_order_relaxed);
    SetEvent(g_wake);
}

void screen_text(const wchar_t* text) {
    constexpr int w = 512, h = 1024;
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bitmap = dc ? CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
    if (bitmap && bits) {
        HFONT font = CreateFontW(-34, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        HGDIOBJ old_bitmap = SelectObject(dc, bitmap), old_font = SelectObject(dc, font);
        memset(bits, 0, size_t(w) * h * 4);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        RECT box{36, 0, w - 36, 0};
        int tall = DrawTextW(dc, text, -1, &box, DT_CENTER | DT_WORDBREAK | DT_CALCRECT | DT_NOPREFIX);
        box = {36, (h - tall) / 2, w - 36, h};
        DrawTextW(dc, text, -1, &box, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
        GdiFlush();
        screen_picture(static_cast<uint8_t*>(bits), w, h, w * 4);
        g_pictures.fetch_sub(1, std::memory_order_relaxed);  // (ce n'est pas une image de la page)
        SelectObject(dc, old_font);
        SelectObject(dc, old_bitmap);
        DeleteObject(font);
    }
    if (bitmap) DeleteObject(bitmap);
    if (dc) DeleteDC(dc);
}

ScreenCount screen_count() { return {g_drawn.load(), g_painted.load(), g_pictures.load(), g_drawn_at.load()}; }
