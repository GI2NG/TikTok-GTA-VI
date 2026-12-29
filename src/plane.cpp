// L'aide de TikTok dans l'interface du jeu, en bas à droite de l'écran.
//
// Le jeu dessine toute son interface (mini-carte, indications, menus) dans une image à part, vidée puis refaite à chaque fois, aux couleurs
// multipliées par leur transparence ; Tequila l'étire ensuite sur la scène (larp-gpu/src/planes.rs). Quand le jeu a fini d'y dessiner, il la rend
// lisible par une « barrière », comme l'écran du téléphone. Juste avant, on y copie nos lignes. Une copie remplace tout, transparence comprise :
// les indications du jeu qui étaient là disparaissent sans aucun fond, et reviennent d'elles-mêmes dès qu'on ne copie plus rien.
//
// Cette image se reconnaît à ce qu'elle contient, jamais à sa seule taille : on en relit un morceau, et elle n'est la bonne que si elle est presque
// vide, si ses couleurs ne dépassent pas sa transparence, et si les pictogrammes du jeu y sont alignés en bas à droite. On apprend ainsi où ils
// sont (la zone sûre de l'écran se règle), combien ils sont, et si le jeu montre des boutons PlayStation ou Xbox.
#include "common.hpp"

#include "hud.hpp"
#include "plane.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace {

const GUID kDevice = {0x189819f1, 0x1db6, 0x4b57, {0xbe, 0x54, 0x18, 0x21, 0x33, 0x9b, 0x85, 0xf7}};
const GUID kResource = {0x696442be, 0xa72e, 0x4059, {0xbc, 0x79, 0x5b, 0x5c, 0x98, 0x04, 0x0f, 0xad}};
constexpr double kInFlight = 170;  // copié il y a moins longtemps : la carte graphique n'a peut-être pas fini

struct Shape {
    uint32_t width = 0, height = 0;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    bool operator==(const Shape& o) const { return width == o.width && height == o.height && format == o.format; }
};

// ---- les textures qui pourraient être l'interface ------------------------------------------------------

struct Reader;
enum Verdict : int { kUnknown, kPerhaps, kNo, kYes };
struct Plane {
    std::atomic<ID3D12Resource*> what;
    Shape shape;
    std::atomic<int> verdict;
    std::atomic<bool> again;        // c'était la bonne la dernière fois que le téléphone est sorti : à revoir
    std::atomic<double> seen, after, painted;
    std::atomic<Reader*> reader;
    int tries;                      // (fil « interface » seulement, comme la suite)
    bool clean;                     // rien du tout sur une bonne part
    const char* why;
};
Plane g_planes[48];
SRWLOCK g_planes_lock = SRWLOCK_INIT;

// Ce qu'on relit d'une texture : son coin en bas à droite, et des lignes entières réparties sur sa hauteur.
constexpr uint32_t kRows = 24, kReaderBytes = 10u << 20, kPattern = 0x5AC3A53C;
struct Plan {
    uint32_t left, top, wide, tall, pitch, row_pitch;
    uint32_t row_at(uint32_t i) const { return pitch * tall + (512 - pitch * tall % 512) % 512 + i * ((row_pitch + 511) & ~511u); }
    uint32_t bytes() const { return row_at(kRows); }
};
Plan plan_of(const Shape& s) {
    Plan p{};
    p.left = (s.width * 62 / 100) & ~7u, p.top = s.height * 55 / 100;
    p.wide = s.width - p.left, p.tall = s.height - p.top;
    p.pitch = (p.wide * 4 + 255) & ~255u, p.row_pitch = (s.width * 4 + 255) & ~255u;
    return p;
}
uint32_t row_of(const Shape& s, uint32_t i) { return uint32_t((i + .5) * s.height / kRows); }

enum : int { kFree, kTaken, kFilling, kFull };
struct Reader {
    ID3D12Resource* buffer = nullptr;
    const uint8_t* memory = nullptr;
    std::atomic<int> state{kFree};
    std::atomic<double> first{0}, last{0};
    std::atomic<int> copies{0};
    Plane* of = nullptr;
    Shape shape;
};
Reader g_readers[3];
std::atomic<bool> g_readers_ready{false};
std::atomic<ID3D12Device*> g_device{nullptr};

// ---- l'aide, dessinée et prête à copier -----------------------------------------------------------------

struct Sheet {
    ID3D12Resource* buffer = nullptr;
    uint8_t* memory = nullptr;
    uint32_t bytes = 0;
    Shape shape;
    struct Band { uint32_t x, y, width, height, at, pitch; } bands[14];
    int count = 0;
    std::atomic<double> used{0};
};
Sheet g_sheets[5];
std::atomic<int> g_ready{-1};

SRWLOCK g_help_lock = SRWLOCK_INIT;
std::vector<Act>* g_acts = nullptr;       // ce qu'il faut montrer
bool g_pad = true;                        // le joueur a une manette en main
std::atomic<bool> g_look{false}, g_help{false}, g_found{false};
std::atomic<double> g_look_since{0}, g_help_since{0}, g_yes_seen{0};  // g_yes_seen : dernière fois que le jeu a fini son interface
std::atomic<uint32_t> g_paints{0};
std::atomic<uint32_t> g_window_width{0}, g_window_height{0};
Shape g_shape;                            // celle de l'interface, une fois trouvée ; publiée par g_found
HANDLE g_wake = nullptr;

bool eight_bits(DXGI_FORMAT f) {
    return (f >= DXGI_FORMAT_R8G8B8A8_TYPELESS && f <= DXGI_FORMAT_R8G8B8A8_UNORM_SRGB) || f == DXGI_FORMAT_B8G8R8A8_UNORM || f == DXGI_FORMAT_B8G8R8A8_TYPELESS ||
           f == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
}
struct Other { std::atomic<uint32_t> size, format; };
Other g_others[16];  // les grandes images qui ne sont pas en 8 bits (pour le journal, si l'on ne trouve rien)
void note_other(const D3D12_RESOURCE_DESC& d) {
    if (d.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D || d.Width < 1280 || d.Height < 720 || d.Width > 8192 || d.Height > 8192 || eight_bits(d.Format)) return;
    uint32_t size = uint32_t(d.Width) << 16 | d.Height;
    for (Other& o : g_others) {
        uint32_t there = o.size.load(std::memory_order_relaxed);
        if (there == size && o.format.load(std::memory_order_relaxed) == uint32_t(d.Format)) return;
        if (there) continue;
        o.format.store(uint32_t(d.Format), std::memory_order_relaxed);
        o.size.store(size, std::memory_order_relaxed);
        return;
    }
}
bool could_be(const D3D12_RESOURCE_DESC& d) {
    return d.Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE2D && d.Width >= 1280 && d.Height >= 720 && d.Width <= 8192 && d.Width * 5 >= uint64_t(d.Height) * 6 &&
           d.Width <= uint64_t(d.Height) * 4 && d.DepthOrArraySize == 1 && d.MipLevels == 1 && d.SampleDesc.Count == 1 && eight_bits(d.Format);
}
// Le jeu fait son interface plus grande que la fenêtre (3840x2160), sauf en 4K : ces textures-là passent d'abord.
bool likely(const Shape& s) { return s.height >= 2000 || (s.width > g_window_width + 8 && s.height > g_window_height + 8); }

Plane* plane_of(ID3D12Resource* texture, const Shape& shape, double now) {
    Plane* spare = nullptr;
    double oldest = now;
    for (Plane& p : g_planes) {
        if (p.what.load(std::memory_order_acquire) == texture) {
            if (p.shape == shape) return &p;
            spare = &p;  // la même adresse, mais une autre texture
            break;
        }
        double seen = p.seen.load(std::memory_order_relaxed);
        if (seen < oldest && !p.reader.load(std::memory_order_relaxed)) oldest = seen, spare = &p;
    }
    if (!spare || spare->reader.load() || !TryAcquireSRWLockExclusive(&g_planes_lock)) return nullptr;
    spare->what.store(nullptr);
    spare->shape = shape;
    spare->verdict = kUnknown;
    spare->again = false;
    spare->after = spare->painted = 0;
    spare->tries = 0;
    spare->clean = false;
    spare->why = nullptr;
    spare->seen = now;
    spare->what.store(texture, std::memory_order_release);
    ReleaseSRWLockExclusive(&g_planes_lock);
    return spare;
}

// Vaut-il la peine de relire cette texture maintenant ?
bool curious(const Plane& p, bool painting, double now) {
    if (now < p.after.load(std::memory_order_relaxed)) return false;
    int verdict = p.verdict.load(std::memory_order_acquire);
    if (verdict == kYes) return p.again.load(std::memory_order_relaxed) && !painting && now - p.painted.load(std::memory_order_relaxed) > 250;
    if (verdict == kNo) return false;
    // Déjà trouvée : reste sa jumelle (le jeu en a deux, et se sert de l'une puis de l'autre). Mais si elle ne sert plus, c'est que le joueur a changé
    // de définition ou d'affichage : on cherche de nouveau.
    if (g_found.load(std::memory_order_acquire) && (now - g_yes_seen < 700 || now - g_look_since < 700)) return p.shape == g_shape;
    return likely(p.shape) || now - g_look_since.load(std::memory_order_relaxed) > 600;
}

Reader* take_reader(Plane& p, ID3D12Resource* texture, double now) {
    if (!g_readers_ready.load(std::memory_order_acquire)) {
        ID3D12Device* device = nullptr;
        if (!g_device.load() && SUCCEEDED(texture->GetDevice(kDevice, reinterpret_cast<void**>(&device)))) {
            ID3D12Device* none = nullptr;
            if (g_device.compare_exchange_strong(none, device)) SetEvent(g_wake);
            else device->Release();
        }
        return nullptr;
    }
    if (plan_of(p.shape).bytes() > kReaderBytes) return nullptr;
    for (Reader& r : g_readers) {
        int free = kFree;
        if (r.state.load(std::memory_order_relaxed) != kFree || !r.state.compare_exchange_strong(free, kTaken)) continue;
        r.of = &p;
        r.shape = p.shape;
        r.copies = 0;
        r.first = r.last = now;
        p.reader.store(&r, std::memory_order_release);
        r.state.store(kFilling, std::memory_order_release);  // (l'autre fil ne la regarde qu'une fois tout écrit)
        return &r;
    }
    return nullptr;
}

void copy_out(ID3D12GraphicsCommandList* list, ID3D12Resource* texture, const Reader& r) {
    Plan plan = plan_of(r.shape);
    D3D12_TEXTURE_COPY_LOCATION from{}, to{};
    from.pResource = texture;
    from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    to.pResource = r.buffer;
    to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    to.PlacedFootprint.Footprint = {r.shape.format, plan.wide, plan.tall, 1, plan.pitch};
    D3D12_BOX box{plan.left, plan.top, 0, r.shape.width, r.shape.height, 1};
    list->CopyTextureRegion(&to, 0, 0, 0, &from, &box);
    to.PlacedFootprint.Footprint = {r.shape.format, r.shape.width, 1, 1, plan.row_pitch};
    for (uint32_t i = 0; i < kRows; ++i) {
        uint32_t y = row_of(r.shape, i);
        to.PlacedFootprint.Offset = plan.row_at(i);
        box = {0, y, 0, r.shape.width, y + 1, 1};
        list->CopyTextureRegion(&to, 0, 0, 0, &from, &box);
    }
}

bool wanted(double now) {
    return g_help.load(std::memory_order_acquire) && g_config.help && !phone_paused() && now - screen_count().drawn_at < 400;
}

}  // namespace

// Le jeu vient de finir une texture, et va la lire. (Appelé par les fils de dessin de Tequila, à chaque image : rien d'autre ici que des copies.)
void plane_finished(ID3D12GraphicsCommandList* list, ID3D12Resource* texture, const D3D12_RESOURCE_DESC& desc, const Turn& turn) {
    if (!g_look.load(std::memory_order_acquire)) return;
    if (!could_be(desc)) {
        if (g_help.load(std::memory_order_relaxed) && !g_found.load(std::memory_order_relaxed)) note_other(desc);
        return;
    }
    double now = clock_ms();
    Plane* p = plane_of(texture, {uint32_t(desc.Width), desc.Height, desc.Format}, now);
    if (!p) return;
    p->seen.store(now, std::memory_order_relaxed);
    bool yes = p->verdict.load(std::memory_order_acquire) == kYes, painting = yes && wanted(now);
    if (yes) g_yes_seen.store(now, std::memory_order_relaxed);
    Reader* r = p->reader.load(std::memory_order_acquire);
    if (!r && curious(*p, painting, now)) r = take_reader(*p, texture, now);
    if (r) {
        // Le jeu peut la finir plusieurs fois par image, en y ajoutant à chaque fois : seule la dernière compte. On copie donc à chaque fois,
        // et on s'arrête quand une autre image commence. (Une fois nos lignes posées, il n'y a plus rien à relire.)
        double last = r->last.load(std::memory_order_relaxed);
        if (painting || (r->copies.load(std::memory_order_relaxed) && (now - last > 8 || now - r->first.load(std::memory_order_relaxed) > 100))) {
            if (painting) r->copies = 0;
            p->reader.store(nullptr, std::memory_order_release);
            r->state.store(kFull, std::memory_order_release);
        } else {
            turn(true, true);
            copy_out(list, texture, *r);
            turn(true, false);
            r->copies.fetch_add(1, std::memory_order_relaxed);
            r->last.store(now, std::memory_order_relaxed);
        }
    }
    if (!painting) return;
    int ready = g_ready.load(std::memory_order_acquire);
    if (ready < 0 || !(g_sheets[ready].shape == p->shape)) return;
    Sheet& sheet = g_sheets[ready];
    sheet.used.store(now, std::memory_order_release);
    p->painted.store(now, std::memory_order_relaxed);
    turn(false, true);
    D3D12_TEXTURE_COPY_LOCATION from{}, to{};
    to.pResource = texture;
    to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    from.pResource = sheet.buffer;
    from.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    for (int i = 0; i < sheet.count; ++i) {
        const Sheet::Band& b = sheet.bands[i];
        from.PlacedFootprint.Offset = b.at;
        from.PlacedFootprint.Footprint = {sheet.shape.format, b.width, b.height, 1, b.pitch};
        list->CopyTextureRegion(&to, b.x, b.y, 0, &from, nullptr);
    }
    turn(false, false);
    g_paints.fetch_add(1, std::memory_order_relaxed);
}

// ---- le fil « interface » : relit, reconnaît, dessine -----------------------------------------------------------

namespace {

Anchor g_anchor;                 // où sont les indications du jeu
Pictures g_pictures = Pictures::PlayStation;
bool g_pictures_known = false;   // le jeu a montré des boutons (et non des touches)

ID3D12Resource* make_buffer(ID3D12Device* device, uint32_t bytes, bool reads, uint8_t** memory) {
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = reads ? D3D12_HEAP_TYPE_READBACK : D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = bytes;
    desc.Height = desc.DepthOrArraySize = desc.MipLevels = 1;
    desc.SampleDesc.Count = 1;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ID3D12Resource* buffer = nullptr;
    HRESULT h = device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, reads ? D3D12_RESOURCE_STATE_COPY_DEST : D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, kResource,
                                                reinterpret_cast<void**>(&buffer));
    D3D12_RANGE nothing{0, 0};
    if (SUCCEEDED(h)) h = buffer->Map(0, reads ? nullptr : &nothing, reinterpret_cast<void**>(memory));
    if (SUCCEEDED(h)) return buffer;
    logf("Aide : pas de mémoire (%08lx)", (unsigned long)h);
    if (buffer) buffer->Release();
    return nullptr;
}

void blank(Reader& r) {
    auto* p = reinterpret_cast<uint32_t*>(const_cast<uint8_t*>(r.memory));
    std::fill(p, p + kReaderBytes / 4, kPattern);
}

void make_readers() {
    ID3D12Device* device = g_device.load();
    if (!device || g_readers_ready) return;
    for (Reader& r : g_readers) {
        if (r.buffer) continue;
        uint8_t* memory = nullptr;
        r.buffer = make_buffer(device, kReaderBytes, true, &memory);
        if (!r.buffer) return;
        r.memory = memory;
        blank(r);
    }
    g_readers_ready.store(true, std::memory_order_release);
}

struct Look { uint32_t all = 0, empty = 0, clear = 0, wrong = 0, missing = 0; };
void look_at(const uint8_t* row, uint32_t count, uint32_t step, Look& look) {
    for (uint32_t x = 0; x < count; x += step) {
        uint32_t v;
        memcpy(&v, row + size_t(x) * 4, 4);
        int a = int(v >> 24), most = int(std::max({v & 255, v >> 8 & 255, v >> 16 & 255}));
        ++look.all;
        look.empty += v == 0;
        look.clear += a <= 100;
        look.missing += v == kPattern;
        look.wrong += most > a + 4;
    }
}

const char* name_of(Pictures p) { return p == Pictures::Xbox ? "boutons Xbox" : p == Pictures::Keys ? "touches" : "boutons PlayStation"; }

void judge(Reader& r, double now) {
    Plane& p = *r.of;
    if (!(p.shape == r.shape) || r.copies == 0) return;
    Plan plan = plan_of(r.shape);
    Look look;
    for (uint32_t i = 0; i < kRows; ++i) look_at(r.memory + plan.row_at(i), r.shape.width, 3, look);
    for (uint32_t y = 0; y < plan.tall; y += 7) look_at(r.memory + size_t(y) * plan.pitch, plan.wide, 5, look);
    ++p.tries;
    bool was = p.verdict == kYes;
    if (look.missing > look.all / 3) {  // la copie n'a jamais été exécutée
        p.after = now + 300;
        p.why = "jamais relue";
        return;
    }
    double clear = double(look.clear) / look.all, wrong = double(look.wrong) / look.all;
    p.clean = look.empty * 3 > look.all;
    if (clear < .35 || wrong > .01) {
        p.why = clear < .35 ? "pas une interface (pleine)" : "pas une interface (couleurs)";
        if (was) logf("Aide : l'interface du jeu a changé de place");
        p.again = false;
        p.verdict = p.tries >= 2 || was ? kNo : kUnknown;
        p.after = now + 250;
        return;
    }
    if (look.empty == look.all) {
        p.why = "vide";
        if (!was) p.verdict = kUnknown;
        p.after = now + 250;
        return;
    }
    Found found = find_hints(r.memory, plan.pitch, int(plan.left), int(plan.top), int(plan.wide), int(plan.tall), int(r.shape.width), int(r.shape.height));
    if (!found.good) {
        p.why = "interface sans indications";
        if (was) p.again = false;
        else p.verdict = kPerhaps;
        p.after = now + 250;
        return;
    }
    p.why = nullptr;
    p.again = false;
    bool moved = !g_found || std::fabs(found.anchor.x - g_anchor.x) > .8 || std::fabs(found.anchor.y - g_anchor.y) > .8 || std::fabs(found.anchor.pitch - g_anchor.pitch) > .5 ||
                 found.anchor.lines != g_anchor.lines || found.anchor.reach > g_anchor.reach + 1;
    if (moved) g_anchor = found.anchor;
    if (found.pictures != Pictures::Keys) g_pictures = found.pictures, g_pictures_known = true;
    if (!g_found || !(g_shape == r.shape)) {
        g_found = false;
        g_shape = r.shape;
        logf("Aide : interface du jeu trouvée, %ux%u, format %d : %d indications (%s), la dernière en %.0f, %.0f, une tous les %.1f", r.shape.width, r.shape.height, int(r.shape.format),
             found.anchor.lines, name_of(found.pictures), found.anchor.x, found.anchor.y, found.anchor.pitch);
    }
    p.verdict.store(kYes, std::memory_order_release);
    g_found.store(true, std::memory_order_release);
}

// Les indications ne se montrent pas (elles peuvent être coupées dans les réglages), mais c'est bien l'interface : à leur place habituelle.
void settle_for_less(double now) {
    int count = 0;
    for (Plane& p : g_planes)
        if (p.what.load() && p.verdict == kPerhaps && p.clean && likely(p.shape) && now - p.seen < 1000) ++count;
    if (count == 0 || count > 3) return;
    for (Plane& p : g_planes) {
        if (!p.what.load() || p.verdict != kPerhaps || !p.clean || !likely(p.shape) || now - p.seen >= 1000) continue;
        if (g_found && !(p.shape == g_shape)) continue;
        if (!g_found) {
            g_shape = p.shape;
            g_anchor = usual_anchor(int(p.shape.width), int(p.shape.height));
            logf("Aide : interface du jeu trouvée, %ux%u, format %d, sans indications : aide mise à leur place habituelle", p.shape.width, p.shape.height, int(p.shape.format));
        }
        p.verdict.store(kYes, std::memory_order_release);
        g_found.store(true, std::memory_order_release);
    }
}

void explain() {
    logf("Aide : interface du jeu introuvable, ses commandes restent affichées. Textures vues :");
    int lines = 0;
    for (Plane& p : g_planes)
        if (p.what.load() && ++lines <= 16) logf("  %ux%u, format %d : %s", p.shape.width, p.shape.height, int(p.shape.format), p.why ? p.why : "pas encore relue");
    if (!lines) logf("  aucune");
    for (Other& o : g_others)
        if (uint32_t size = o.size) logf("  %ux%u, format %u : pas en 8 bits", size >> 16, size & 0xffff, o.format.load());
}

struct Drawn {
    std::vector<HelpLine> lines;
    Anchor anchor;
    Shape shape;
};

bool draw(const Drawn& d, ID3D12Device* device, double now) {
    int ready = g_ready.load(), best = -1;
    double oldest = 0;
    for (int i = 0; i < int(std::size(g_sheets)); ++i) {
        if (i == ready) continue;
        double used = g_sheets[i].used.load(std::memory_order_acquire);
        if (best < 0 || used < oldest) best = i, oldest = used;
    }
    if (oldest > 0 && now - oldest < kInFlight) return false;
    std::vector<Strip> strips = draw_help(d.lines, d.anchor, int(d.shape.width), int(d.shape.height));
    uint32_t bytes = 0;
    for (const Strip& s : strips) bytes += (((uint32_t(s.width) * 4 + 255) & ~255u) * uint32_t(s.height) + 511) & ~511u;
    Sheet& sheet = g_sheets[best];
    if (sheet.bytes < bytes) {
        if (sheet.buffer) sheet.buffer->Release();
        sheet.bytes = (bytes * 5 / 4 + 0xffff) & ~0xffffu;
        sheet.buffer = make_buffer(device, sheet.bytes, false, &sheet.memory);
        if (!sheet.buffer) return sheet.bytes = 0, false;
    }
    bool swap = d.shape.format == DXGI_FORMAT_B8G8R8A8_UNORM || d.shape.format == DXGI_FORMAT_B8G8R8A8_TYPELESS || d.shape.format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    (void)swap;  // (nos couleurs sont des gris : le même octet partout, dans un sens comme dans l'autre)
    sheet.shape = d.shape;
    sheet.count = 0;
    uint32_t at = 0;
    for (const Strip& s : strips) {
        if (sheet.count == int(std::size(sheet.bands))) break;
        uint32_t pitch = (uint32_t(s.width) * 4 + 255) & ~255u;
        for (int y = 0; y < s.height; ++y) memcpy(sheet.memory + at + size_t(y) * pitch, s.pixels.data() + size_t(y) * size_t(s.width) * 4, size_t(s.width) * 4);
        sheet.bands[sheet.count++] = {uint32_t(s.x), uint32_t(s.y), uint32_t(s.width), uint32_t(s.height), at, pitch};
        at += (pitch * uint32_t(s.height) + 511) & ~511u;
    }
    MemoryBarrier();
    g_ready.store(best, std::memory_order_release);
    return true;
}

DWORD WINAPI interfaces(void*) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    Drawn drawn;
    bool explained = false;
    double next_window = 0;
    for (;;) {
        WaitForSingleObject(g_wake, g_look ? 15 : INFINITE);
        double now = clock_ms();
        if (HWND game = now >= next_window ? game_window() : nullptr) {
            next_window = now + 1000;
            RECT r;
            if (GetClientRect(game, &r) && r.right > 0) g_window_width = uint32_t(r.right), g_window_height = uint32_t(r.bottom);
        }
        make_readers();
        for (Reader& r : g_readers) {
            int state = r.state.load(std::memory_order_acquire);
            double last = r.last.load(std::memory_order_relaxed);
            if (state == kFilling && now - last > 400) {  // le jeu ne s'en sert plus
                Reader* mine = &r;
                if (r.of->reader.compare_exchange_strong(mine, nullptr)) r.state = state = kFull;
            }
            if (state != kFull || now - last < kInFlight) continue;
            judge(r, now);
            blank(r);
            r.of = nullptr;
            r.state.store(kFree, std::memory_order_release);
        }
        bool help = g_help;
        double since = now - g_help_since;
        if (help && since > 1200 && now - g_look_since > 2000) settle_for_less(now);
        if (!help) explained = false;
        else if (!g_found && since > 7000 && !explained) explained = true, explain();
        if (!g_found || !g_device.load()) continue;
        Drawn next;
        AcquireSRWLockShared(&g_help_lock);
        std::vector<Act> acts = *g_acts;
        bool pad = g_pad;
        ReleaseSRWLockShared(&g_help_lock);
        if (acts.empty()) continue;
        int wish = g_config.symbols;
        Pictures pictures = !pad ? Pictures::Keys : wish == 1 ? Pictures::PlayStation : wish == 2 ? Pictures::Xbox : g_pictures_known ? g_pictures : Pictures::PlayStation;
        for (Act act : acts) next.lines.push_back(help_line(act, pictures));
        next.anchor = g_anchor;
        next.shape = g_shape;
        // Les indications du jeu changent selon ce qu'il montre : une ligne de plus, ou plus large, ne doit pas dépasser des nôtres.
        next.anchor.reach = std::max(next.anchor.reach, 320 * next.anchor.unit);
        next.anchor.lines = std::max(next.anchor.lines, 4);
        bool same = g_ready >= 0 && next.lines == drawn.lines && next.shape == drawn.shape && memcmp(&next.anchor, &drawn.anchor, sizeof(Anchor)) == 0;
        if (!same && draw(next, g_device.load(), now)) drawn = next;
    }
}

}  // namespace

void help_start() {
    g_acts = new std::vector<Act>;
    g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (HANDLE thread = CreateThread(nullptr, 0, interfaces, nullptr, 0, nullptr)) CloseHandle(thread);
}

void help_look(bool on) {
    if (on && !g_look) {
        // Le téléphone sort : ce qu'on croyait savoir est à revoir (la définition, la zone sûre ou la manette ont pu changer).
        for (Plane& p : g_planes) {
            if (p.verdict == kNo) p.verdict = kUnknown;
            else if (p.verdict == kYes) p.again = true;
            p.tries = 0;
            p.after = 0;
        }
        g_look_since = clock_ms();
    }
    g_look = on;
    SetEvent(g_wake);
}

void help_show(const Act* acts, int count, bool pad) {
    AcquireSRWLockExclusive(&g_help_lock);
    if (count) g_acts->assign(acts, acts + count), g_pad = pad;  // (vide : le dernier dessin reste prêt, mais n'est plus copié)
    ReleaseSRWLockExclusive(&g_help_lock);
    if (count && !g_help) g_help_since = clock_ms();
    g_help.store(count != 0, std::memory_order_release);
    SetEvent(g_wake);
}

uint32_t help_paints() { return g_paints.load(); }
