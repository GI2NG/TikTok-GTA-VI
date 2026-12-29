// La page TikTok : un navigateur WebView2 sans fenêtre visible, dont Windows nous donne chaque image.
//
//   navigateur --(composition)--> visuel de 512x1024 --(Windows.Graphics.Capture)--> texture D3D11 --(mémoire)--> screen.cpp
//
// Si Windows ne donne pas d'image, on les demande au navigateur lui-même (Page.startScreencast) : plus lent, mais sans rien d'autre.
// Tout se passe sur un seul fil, qui a sa file de messages. Il ne démarre que la première fois que le téléphone sort.
#include "common.hpp"

#include "abi.hpp"

#include <d3d11.h>
#include <dxgi.h>
#include <roapi.h>
#include <shellapi.h>
#include <wincodec.h>

#include <functional>
#include <vector>

namespace {

constexpr int kWidth = 512, kHeight = 1024;    // l'écran du téléphone, pixel pour pixel
constexpr double kPageWidth = 1080;            // largeur de la page : celle d'un écran d'ordinateur en hauteur, réduite ensuite

// ---- outils COM --------------------------------------------------------------------------

const GUID kUnknown = {0, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};

template <class T>
class Com {
    T* p_ = nullptr;

public:
    Com() = default;
    Com(const Com&) = delete;
    Com& operator=(const Com&) = delete;
    ~Com() { clear(); }
    void clear() {
        T* p = p_;
        p_ = nullptr;
        if (p) p->Release();
    }
    T* get() const { return p_; }
    T* operator->() const { return p_; }
    explicit operator bool() const { return p_ != nullptr; }
    T** out() {
        clear();
        return &p_;
    }
    HRESULT from(IUnknown* other, const GUID& iid) {
        clear();
        return other ? other->QueryInterface(iid, reinterpret_cast<void**>(&p_)) : E_POINTER;
    }
    HRESULT from(IUnknown* other) { return from(other, T::iid); }
};

// Une réponse que WebView2 rappelle.
template <class I, class A, class B>
class Handler final : public I {
    std::atomic<ULONG> count_{1};
    std::function<void(A, B)> call_;

public:
    explicit Handler(std::function<void(A, B)> call) : call_(std::move(call)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
        if (!out) return E_POINTER;
        bool good = IsEqualGUID(iid, I::iid) || IsEqualGUID(iid, kUnknown);
        *out = good ? static_cast<I*>(this) : nullptr;
        if (good) AddRef();
        return good ? S_OK : E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++count_; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG left = --count_;
        if (left == 0) delete this;
        return left;
    }
    HRESULT STDMETHODCALLTYPE Invoke(A a, B b) override {
        call_(a, b);
        return S_OK;
    }
};
using Made = std::function<void(HRESULT, IUnknown*)>;
using Event = std::function<void(IUnknown*, IUnknown*)>;
using Text = std::function<void(HRESULT, LPCWSTR)>;

// Donne un gestionnaire à `use`, puis lâche notre référence : celui qui l'a reçu garde la sienne.
template <class I, class F, class U>
HRESULT with(F call, U use) {
    I* h;
    if constexpr (std::is_same_v<F, Made>) h = new Handler<I, HRESULT, IUnknown*>(std::move(call));
    else if constexpr (std::is_same_v<F, Event>) h = new Handler<I, IUnknown*, IUnknown*>(std::move(call));
    else h = new Handler<I, HRESULT, LPCWSTR>(std::move(call));
    HRESULT done = use(static_cast<IUnknown*>(h));
    h->Release();
    return done;
}

LPWSTR copy(const std::wstring& text) {
    size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    auto p = static_cast<LPWSTR>(CoTaskMemAlloc(bytes));
    if (p) memcpy(p, text.c_str(), bytes);
    return p;
}
std::wstring take(LPWSTR text) {
    std::wstring out = text ? text : L"";
    CoTaskMemFree(text);
    return out;
}

// Les réglages de lancement du navigateur.
class Options final : public abi::ICoreWebView2EnvironmentOptions {
    std::atomic<ULONG> count_{1};
    std::wstring arguments_;

public:
    explicit Options(std::wstring arguments) : arguments_(std::move(arguments)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
        if (!out) return E_POINTER;
        bool good = IsEqualGUID(iid, ICoreWebView2EnvironmentOptions::iid) || IsEqualGUID(iid, kUnknown);
        *out = good ? static_cast<abi::ICoreWebView2EnvironmentOptions*>(this) : nullptr;
        if (good) AddRef();
        return good ? S_OK : E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++count_; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG left = --count_;
        if (left == 0) delete this;
        return left;
    }
    static HRESULT give(LPWSTR* to, const std::wstring& text) {
        if (!to) return E_POINTER;
        *to = copy(text);
        return *to ? S_OK : E_OUTOFMEMORY;
    }
    HRESULT STDMETHODCALLTYPE AdditionalBrowserArguments(LPWSTR* value) override { return give(value, arguments_); }
    HRESULT STDMETHODCALLTYPE SetAdditionalBrowserArguments(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE Language(LPWSTR* value) override { return give(value, L""); }
    HRESULT STDMETHODCALLTYPE SetLanguage(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE TargetCompatibleBrowserVersion(LPWSTR* value) override { return give(value, L"100.0.1185.36"); }
    HRESULT STDMETHODCALLTYPE SetTargetCompatibleBrowserVersion(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE AllowSingleSignOnUsingOSPrimaryAccount(BOOL* allow) override {
        if (!allow) return E_POINTER;
        *allow = FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetAllowSingleSignOnUsingOSPrimaryAccount(BOOL) override { return S_OK; }
};

// ---- Windows Runtime, chargé à la main : TikTok.asi démarre même s'il manque -------------------------

struct Runtime {
    HRESULT(WINAPI* initialize)(int);
    HRESULT(WINAPI* activate)(HSTRING, IInspectable**);
    HRESULT(WINAPI* factory)(HSTRING, REFIID, void**);
    HRESULT(WINAPI* make_string)(LPCWSTR, UINT32, HSTRING*);
    HRESULT(WINAPI* drop_string)(HSTRING);
    bool load() {
        HMODULE base = system_library(L"combase.dll");
        initialize = function<decltype(initialize)>(base, "RoInitialize");
        activate = function<decltype(activate)>(base, "RoActivateInstance");
        factory = function<decltype(factory)>(base, "RoGetActivationFactory");
        make_string = function<decltype(make_string)>(base, "WindowsCreateString");
        drop_string = function<decltype(drop_string)>(base, "WindowsDeleteString");
        return initialize && activate && factory && make_string && drop_string;
    }
} g_ro{};

template <class T>
HRESULT factory_of(const wchar_t* name, Com<T>& out) {
    HSTRING text = nullptr;
    HRESULT h = g_ro.make_string(name, UINT32(wcslen(name)), &text);
    if (SUCCEEDED(h)) h = g_ro.factory(text, T::iid, reinterpret_cast<void**>(out.out()));
    g_ro.drop_string(text);
    return h;
}

// ---- capture : les images du visuel ----------------------------------------------------------------

const GUID kDxgiDevice = {0x54ec77fa, 0x1377, 0x44e6, {0x8c, 0x32, 0x88, 0xfd, 0x5f, 0x44, 0xc8, 0x4c}};
const GUID kTexture = {0x6f15aaf2, 0xd208, 0x4e89, {0x9a, 0xb4, 0x48, 0x95, 0x35, 0xd3, 0x4f, 0x9c}};

class Capture {
    static constexpr int kRing = 3;
    Com<ID3D11Device> device_;
    Com<ID3D11DeviceContext> context_;
    Com<abi::IDirect3DDevice> shared_;
    Com<abi::IGraphicsCaptureItem> item_;
    Com<abi::IDirect3D11CaptureFramePool> pool_;
    Com<abi::IGraphicsCaptureSession> session_;
    Com<ID3D11Texture2D> ring_[kRing];  // lisibles par le processeur
    bool busy_[kRing] = {};
    int next_ = 0, oldest_ = 0;
    Com<abi::IDirect3D11CaptureFrame> held_;

    static void close(IUnknown* object) {
        Com<abi::IClosable> c;
        if (object && SUCCEEDED(c.from(object))) c->Close();
    }
    HRESULT device() {
        if (device_ && device_->GetDeviceRemovedReason() == S_OK) return S_OK;
        for (bool& b : busy_) b = false;
        next_ = oldest_ = 0;
        HMODULE d3d11 = system_library(L"d3d11.dll");
        auto create = function<HRESULT(WINAPI*)(void*, int, HMODULE, UINT, const int*, UINT, UINT, ID3D11Device**, int*, ID3D11DeviceContext**)>(d3d11, "D3D11CreateDevice");
        auto wrap = function<HRESULT(WINAPI*)(IDXGIDevice*, IInspectable**)>(d3d11, "CreateDirect3D11DeviceFromDXGIDevice");
        if (!create || !wrap) return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
        HRESULT h = create(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, device_.out(), nullptr, context_.out());
        Com<IDXGIDevice> dxgi;
        if (SUCCEEDED(h)) h = dxgi.from(device_.get(), kDxgiDevice);
        Com<IInspectable> wrapped;
        if (SUCCEEDED(h)) h = wrap(dxgi.get(), wrapped.out());
        if (SUCCEEDED(h)) h = shared_.from(wrapped.get());
        D3D11_TEXTURE2D_DESC d{};
        d.Width = kWidth;
        d.Height = kHeight;
        d.MipLevels = d.ArraySize = d.SampleDesc.Count = 1;
        d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        d.Usage = D3D11_USAGE_STAGING;
        d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        for (auto& t : ring_)
            if (SUCCEEDED(h)) h = device_->CreateTexture2D(&d, nullptr, t.out());
        if (FAILED(h)) device_.clear();
        return h;
    }

public:
    uint32_t frames = 0, empty = 0;  // images reçues ; parmi elles, celles où il n'y a rien du tout
    double last = 0;
    const char* step = "";

    bool running() const { return bool(session_); }

    HRESULT start(IUnknown* visual) {
        stop();
        step = "Direct3D 11";
        HRESULT h = device();
        if (FAILED(h)) return h;
        step = "GraphicsCaptureItem";
        Com<abi::IGraphicsCaptureItemStatics> items;
        Com<IInspectable> made;
        h = factory_of(L"Windows.Graphics.Capture.GraphicsCaptureItem", items);
        if (SUCCEEDED(h)) h = items->CreateFromVisual(visual, made.out());
        if (SUCCEEDED(h)) h = item_.from(made.get());
        if (FAILED(h)) return h;
        step = "Direct3D11CaptureFramePool";
        Com<abi::IDirect3D11CaptureFramePoolStatics2> pools;
        h = factory_of(L"Windows.Graphics.Capture.Direct3D11CaptureFramePool", pools);
        if (SUCCEEDED(h)) h = pools->CreateFreeThreaded(shared_.get(), DXGI_FORMAT_B8G8R8A8_UNORM, 2, {kWidth, kHeight}, made.out());
        if (SUCCEEDED(h)) h = pool_.from(made.get());
        if (FAILED(h)) return h;
        step = "GraphicsCaptureSession";
        h = pool_->CreateCaptureSession(item_.get(), made.out());
        if (SUCCEEDED(h)) h = session_.from(made.get());
        if (FAILED(h)) return h;
        Com<abi::IGraphicsCaptureSession2> cursor;
        if (SUCCEEDED(cursor.from(session_.get()))) cursor->SetIsCursorCaptureEnabled(FALSE);
        Com<abi::IGraphicsCaptureSession3> border;
        if (SUCCEEDED(border.from(session_.get()))) border->SetIsBorderRequired(FALSE);
        h = session_->StartCapture();
        if (FAILED(h)) stop();
        return h;
    }

    void stop() {
        if (held_) close(held_.get());
        held_.clear();
        if (session_) close(session_.get());
        session_.clear();
        if (pool_) close(pool_.get());
        pool_.clear();
        item_.clear();
    }

    // Prend ce qui est arrivé. `show` : le donner aussi à l'écran du téléphone. Rend vrai tant qu'une image est en route.
    bool pump(bool show) {
        if (!session_) return false;
        for (int i = 0; i < 4; ++i) {
            Com<IInspectable> made;
            if (FAILED(pool_->TryGetNextFrame(made.out())) || !made) break;
            if (held_) close(held_.get());  // seule la plus récente compte
            held_.from(made.get());
        }
        if (held_ && !busy_[next_]) {
            Com<IInspectable> surface;
            Com<abi::IDirect3DDxgiInterfaceAccess> access;
            Com<ID3D11Texture2D> texture;
            HRESULT h = held_->Surface(surface.out());
            if (SUCCEEDED(h)) h = access.from(surface.get());
            if (SUCCEEDED(h)) h = access->GetInterface(kTexture, reinterpret_cast<void**>(texture.out()));
            if (SUCCEEDED(h)) {
                D3D11_TEXTURE2D_DESC d{};
                texture->GetDesc(&d);
                D3D11_BOX box{0, 0, 0, d.Width < UINT(kWidth) ? d.Width : UINT(kWidth), d.Height < UINT(kHeight) ? d.Height : UINT(kHeight), 1};
                context_->CopySubresourceRegion(ring_[next_].get(), 0, 0, 0, 0, texture.get(), 0, &box);
                context_->Flush();
                busy_[next_] = true;
                next_ = (next_ + 1) % kRing;
            }
            close(held_.get());
            held_.clear();
        }
        while (busy_[oldest_]) {
            D3D11_MAPPED_SUBRESOURCE m{};
            HRESULT h = context_->Map(ring_[oldest_].get(), 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &m);
            if (h == DXGI_ERROR_WAS_STILL_DRAWING) break;
            if (SUCCEEDED(h)) {
                auto* pixels = static_cast<const uint8_t*>(m.pData);
                ++frames;
                last = clock_ms();
                bool blank = true;  // même pas de fond : le visuel est vide
                for (int y = 32; blank && y < kHeight; y += 64)
                    for (int x = 32; blank && x < kWidth; x += 64) blank = pixels[y * m.RowPitch + x * 4 + 3] == 0;
                if (blank) ++empty;
                else if (show) screen_picture(pixels, kWidth, kHeight, m.RowPitch);
                context_->Unmap(ring_[oldest_].get(), 0);
            }
            busy_[oldest_] = false;
            oldest_ = (oldest_ + 1) % kRing;
        }
        return held_ || busy_[oldest_];
    }
};

// ---- où est WebView2 ------------------------------------------------------------------------------------

std::wstring registry_text(HKEY root, const wchar_t* key, const wchar_t* name, DWORD view) {
    HKEY open;
    if (RegOpenKeyExW(root, key, 0, KEY_READ | view, &open) != ERROR_SUCCESS) return {};
    wchar_t text[1024];
    DWORD size = sizeof text - sizeof(wchar_t), type = 0;
    LONG got = RegQueryValueExW(open, name, nullptr, &type, reinterpret_cast<BYTE*>(text), &size);
    RegCloseKey(open);
    if (got != ERROR_SUCCESS || type != REG_SZ) return {};
    text[size / sizeof(wchar_t)] = 0;
    return text;
}

std::wstring find_browser() {
    const std::wstring end = L"\\EBWebView\\x64\\EmbeddedBrowserWebView.dll";
    for (HKEY root : {HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER})
        for (DWORD view : {KEY_WOW64_32KEY, KEY_WOW64_64KEY}) {
            std::wstring folder = registry_text(root, L"SOFTWARE\\Microsoft\\EdgeUpdate\\ClientState\\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}", L"EBWebView", DWORD(view));
            if (!folder.empty() && is_file(folder + end)) return folder + end;
        }
    // Sinon, à sa place habituelle, la version la plus récente.
    std::wstring best;
    int most[4] = {};
    for (const wchar_t* base : {L"%ProgramFiles(x86)%", L"%ProgramFiles%", L"%LOCALAPPDATA%"}) {
        wchar_t folder[MAX_PATH];
        DWORD size = ExpandEnvironmentStringsW((std::wstring(base) + L"\\Microsoft\\EdgeWebView\\Application\\").c_str(), folder, MAX_PATH);
        if (size == 0 || size > MAX_PATH) continue;
        WIN32_FIND_DATAW found;
        HANDLE search = FindFirstFileW((std::wstring(folder) + L"*").c_str(), &found);
        if (search == INVALID_HANDLE_VALUE) continue;
        do {
            int v[4] = {};
            if (swscanf(found.cFileName, L"%d.%d.%d.%d", &v[0], &v[1], &v[2], &v[3]) != 4 || !is_file(folder + std::wstring(found.cFileName) + end)) continue;
            bool newer = false;
            for (int i = 0; i < 4; ++i)
                if (v[i] != most[i]) { newer = v[i] > most[i]; break; }
            if (newer) {
                memcpy(most, v, sizeof most);
                best = folder + std::wstring(found.cFileName) + end;
            }
        } while (FindNextFileW(search, &found));
        FindClose(search);
    }
    return best;
}

// ---- le tout ------------------------------------------------------------------------------------------------

SRWLOCK g_lock = SRWLOCK_INIT;
std::vector<Ask>* g_asked = nullptr;
HANDLE g_wake = nullptr;
std::atomic<bool> g_window_open{false};
std::atomic<View> g_view{View::Other};

enum Tab { kHome, kFriends, kMessages, kProfile, kTabs };

// Une page de TikTok. Il y en a deux : l'accueil, gardé tel quel d'un bout à l'autre de la partie, et une seconde pour les autres onglets, qui
// n'existe que lorsqu'on s'en sert.
struct Page {
    explicit Page(const char* n) : name(n) {}
    const char* name;
    int birth = 0;                  // change à chaque naissance : une réponse en retard se reconnaît
    bool making = false, prepared = false, ready = false, visible = false, failed = false, playing = false;
    Com<abi::ICoreWebView2Controller> controller;
    Com<abi::ICoreWebView2CompositionController> composition;
    Com<abi::ICoreWebView2> web;
    Com<abi::ICoreWebView2_8> web8;
    Com<abi::ICoreWebView2DevToolsProtocolEventReceiver> receiver;
    std::wstring address;
    std::string kind;               // ce que la page dit être : feed, friends, messages, profile, login
    int tab = kHome;                // l'onglet pour lequel elle a été chargée
    double asked_at = 0, ready_at = 0, beat_at = 0, retry_at = 0;
    int failures = 0;
    std::string view = "wait";      // ce qu'elle montre
    bool paused = false, muted = false, liked = false;
};

class Web {
    HWND hidden_ = nullptr;
    Com<IInspectable> compositor_, target_;
    Com<IUnknown> queue_;
    Com<abi::IVisual> visual_;
    bool composed_ = false;
    Capture capture_;

    bool starting_ = false;
    std::wstring folder_;       // données du navigateur, dont la connexion à TikTok
    Com<abi::ICoreWebView2Environment3> environment_;
    Page home_{"accueil"}, side_{"onglet"};
    Page* shown_ = &home_;      // celle que l'on voit
    Com<IWICImagingFactory> images_;

    bool open_ = false, muted_ = false, silent_ = true, cast_ = false, pad_ = true;
    int volume_ = 100, stalls_ = 0;
    uint32_t cast_frames_ = 0;
    double begun_at_ = 0, begin_at_ = 0, opened_at_ = 0, dots_at_ = 0, cast_last_ = 0, watched_at_ = 0, seen_at_ = 0;
    int dots_ = 0;

    int tab_ = kHome;           // l'onglet voulu
    bool arrived_ = true;       // et montré
    double tab_at_ = 0;
    const char* note_ = "";     // le mot affiché à sa place
    int account_ = -1;          // connecté : 1, non : 0, pas encore su : -1
    std::string me_;            // son pseudo (jamais écrit dans le journal)

    HWND window_ = nullptr;     // la fenêtre de connexion
    Com<abi::ICoreWebView2Controller> window_controller_;
    Com<abi::ICoreWebView2> window_page_;

    static LRESULT CALLBACK hidden_proc(HWND window, UINT message, WPARAM w, LPARAM l) {
        if (message == WM_NCHITTEST) return HTTRANSPARENT;
        if (message == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
        return DefWindowProcW(window, message, w, l);
    }

    // ---- fenêtre et visuel

    bool make_window() {
        WNDCLASSW c{};
        c.lpfnWndProc = hidden_proc;
        c.hInstance = g_self;
        c.lpszClassName = L"TikTokAsiPage";
        RegisterClassW(&c);
        c.lpfnWndProc = window_proc;
        c.lpszClassName = L"TikTokAsiWindow";
        c.hCursor = LoadCursorW(nullptr, reinterpret_cast<const wchar_t*>(IDC_ARROW));
        c.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
        RegisterClassW(&c);
        hidden_ = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT | WS_EX_NOREDIRECTIONBITMAP, L"TikTokAsiPage", L"TikTok", WS_POPUP, 0, 0,
                                  kWidth, kHeight, nullptr, nullptr, g_self, nullptr);
        return hidden_ != nullptr;
    }

    // Derrière la fenêtre du jeu : visible pour Windows, invisible pour le joueur. Quand le jeu n'est plus devant (Alt+Tab, réduit), dans le coin
    // en bas à droite du bureau, où il n'en dépasse qu'un point.
    void place_window() {
        DWORD process = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &process);
        HWND game = game_window();
        RECT r{};
        POINT at{GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN) - 1, GetSystemMetrics(SM_YVIRTUALSCREEN) + GetSystemMetrics(SM_CYVIRTUALSCREEN) - 1};
        if (process == GetCurrentProcessId() && game && !IsIconic(game) && GetWindowRect(game, &r)) at = {r.left, r.top};
        if (at.x == placed_.x && at.y == placed_.y) return;
        placed_ = at;
        SetWindowPos(hidden_, HWND_BOTTOM, at.x, at.y, kWidth, kHeight, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
    POINT placed_{-99999, 0};
    double placed_at_ = 0;

    HRESULT compose() {
        // Compositor a besoin d'une file DispatcherQueue sur son fil.
        struct QueueOptions { DWORD size; int thread, apartment; } options{sizeof(QueueOptions), 2 /* ce fil */, 0};
        auto make_queue = function<HRESULT(WINAPI*)(const QueueOptions*, IUnknown**)>(system_library(L"CoreMessaging.dll"), "CreateDispatcherQueueController");
        if (!make_queue) return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
        HRESULT h = make_queue(&options, queue_.out());
        if (FAILED(h)) return h;
        const wchar_t name[] = L"Windows.UI.Composition.Compositor";
        HSTRING text = nullptr;
        h = g_ro.make_string(name, UINT32(wcslen(name)), &text);
        if (SUCCEEDED(h)) h = g_ro.activate(text, compositor_.out());
        g_ro.drop_string(text);
        Com<abi::ICompositor> compositor;
        if (SUCCEEDED(h)) h = compositor.from(compositor_.get());
        Com<abi::ICompositorDesktopInterop> desktop;
        if (SUCCEEDED(h)) h = desktop.from(compositor_.get());
        if (SUCCEEDED(h)) h = desktop->CreateDesktopWindowTarget(hidden_, FALSE, target_.out());
        Com<IInspectable> made;
        if (SUCCEEDED(h)) h = compositor->CreateContainerVisual(made.out());
        if (SUCCEEDED(h)) h = visual_.from(made.get());
        if (SUCCEEDED(h)) h = visual_->SetSize({float(kWidth), float(kHeight)});
        Com<abi::ICompositionTarget> target;
        if (SUCCEEDED(h)) h = target.from(target_.get());
        if (SUCCEEDED(h)) h = target->SetRoot(visual_.get());
        return h;
    }

    void begin_capture() {
        if (!composed_ || cast_) return;
        HRESULT h = capture_.start(visual_.get());
        if (SUCCEEDED(h)) logf("Images : capture Windows en marche");
        else {
            logf("Images : capture Windows impossible (%s, %08lx), le navigateur les donnera lui-même", capture_.step, (unsigned long)h);
            cast_ = true;
        }
    }

    // ---- navigateur

    void fail(const wchar_t* shown, const char* what, HRESULT h) {
        logf("%s (%08lx)", what, (unsigned long)h);
        starting_ = false;
        begin_at_ = clock_ms() + 15000;
        trouble_ = shown;
    }
    std::wstring trouble_;  // ce que le joueur doit lire à la place de l'image

    void begin() {
        if (starting_ || environment_) return;
        starting_ = true;
        begun_at_ = clock_ms();
        begin_at_ = 0;
        std::wstring path = find_browser();
        if (path.empty()) return fail(L"WebView2 est introuvable.\n\nInstalle « WebView2 Runtime » depuis le site de Microsoft, puis relance le jeu.", "Navigateur : WebView2 introuvable", E_FAIL);
        HMODULE client = LoadLibraryW(path.c_str());
        using Create = HRESULT(STDMETHODCALLTYPE*)(bool, int, PCWSTR, IUnknown*, IUnknown*);
        auto create = function<Create>(client, "CreateWebViewEnvironmentWithOptionsInternal");
        if (!create) return fail(L"WebView2 n'a pas pu être chargé.", "Navigateur : bibliothèque refusée", HRESULT_FROM_WIN32(GetLastError()));
        logf("Navigateur : %s", narrow(path.substr(0, path.find(L"\\EBWebView\\"))).c_str());
        auto* options = new Options(
            L"--autoplay-policy=no-user-gesture-required --disable-background-timer-throttling --disable-renderer-backgrounding "
            L"--disable-backgrounding-occluded-windows --disable-direct-composition-video-overlays "
            L"--disable-features=CalculateNativeWinOcclusion,IntensiveWakeUpThrottling,HardwareMediaKeyHandling");
        HRESULT h = with<abi::ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler, Made>(
            [this](HRESULT error, IUnknown* made) { on_environment(error, made); },
            [&](IUnknown* handler) { return create(true, 0, folder_.c_str(), options, handler); });
        options->Release();
        if (FAILED(h)) refused(h);
    }

    // Les données peuvent être tenues par un navigateur lancé autrement (l'ancien mod) : on en prend d'autres, à côté.
    void refused(HRESULT h) {
        const wchar_t second[] = L"-2";
        if (folder_.size() > 2 && folder_.compare(folder_.size() - 2, 2, second) != 0) {
            logf("Navigateur : dossier de données refusé (%08lx), on en prend un autre", (unsigned long)h);
            folder_ += second;
            starting_ = false;
            begin_at_ = clock_ms() + 300;
            return;
        }
        fail(L"Le navigateur n'a pas démarré.\n\nLe détail est dans TikTok.log.", "Navigateur : démarrage refusé", h);
    }

    void on_environment(HRESULT error, IUnknown* made) {
        if (FAILED(error) || !made) return refused(error);
        if (FAILED(environment_.from(made))) return fail(L"WebView2 est trop ancien : mets Windows à jour.", "Navigateur : WebView2 trop ancien", E_NOINTERFACE);
        LPWSTR version = nullptr;
        if (SUCCEEDED(environment_->BrowserVersionString(&version))) logf("Navigateur : version %s", narrow(take(version)).c_str());
        home_.address = g_config.url;
        home_.asked_at = begun_at_;
        HRESULT h = make(home_);
        if (FAILED(h)) {
            environment_.clear();
            fail(L"Le navigateur n'a pas démarré.", "Navigateur : pas de page", h);
        }
    }

    HRESULT make(Page& p) {
        int birth = ++p.birth;
        p.making = true;
        Made done = [this, &p, birth](HRESULT error, IUnknown* made) { on_controller(p, birth, error, made); };
        HRESULT h = composed_ ? with<abi::ICoreWebView2CreateCoreWebView2CompositionControllerCompletedHandler, Made>(
                                    done, [&](IUnknown* handler) { return environment_->CreateCoreWebView2CompositionController(hidden_, handler); })
                              : with<abi::ICoreWebView2CreateCoreWebView2ControllerCompletedHandler, Made>(
                                    done, [&](IUnknown* handler) { return environment_->CreateCoreWebView2Controller(hidden_, handler); });
        if (FAILED(h)) p.making = false;
        return h;
    }

    void on_controller(Page& p, int birth, HRESULT error, IUnknown* made) {
        if (birth != p.birth) {  // refermée avant d'être née
            Com<abi::ICoreWebView2Controller> late;
            if (SUCCEEDED(late.from(made))) late->Close();
            return;
        }
        p.making = false;
        Com<IUnknown> web;
        if (FAILED(error) || !made || FAILED(p.controller.from(made)) || FAILED(p.controller->CoreWebView2(web.out())) || FAILED(p.web.from(web.get()))) {
            if (&p == &side_) {
                logf("Navigateur : seconde page refusée (%08lx)", (unsigned long)error);
                p.failed = true;
                p.retry_at = clock_ms() + 10000;
                p.controller.clear();
                return;
            }
            home_.controller.clear();
            environment_.clear();
            return fail(L"Le navigateur n'a pas démarré.", "Navigateur : page refusée", error);
        }
        Com<abi::ICoreWebView2Controller3> scale;
        if (SUCCEEDED(scale.from(made))) {
            scale->SetBoundsMode(0 /* pixels vrais */);
            scale->SetShouldDetectMonitorScaleChanges(FALSE);
            scale->SetRasterizationScale(1.0);
        }
        Com<abi::ICoreWebView2Controller2> colour;
        if (SUCCEEDED(colour.from(made))) colour->SetDefaultBackgroundColor({255, 0, 0, 0});
        p.controller->SetBounds({0, 0, kWidth, kHeight});
        p.controller->SetZoomFactor(kWidth / kPageWidth);
        if (composed_) p.composition.from(made);
        p.web8.from(web.get());
        settle(p.web.get(), true);
        if (p.web8) p.web8->SetIsMuted(TRUE);
        listen(p, birth);
        if (&p == shown_) {
            plug(p, true);
            see(p, true);
            hush(!open_ || screen_count().pictures == 0);
        } else see(p, false);
        starting_ = false;
        std::wstring script = widen(resource(kPage));
        with<abi::ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler, Text>(
            [this, &p, birth](HRESULT, LPCWSTR) {
                if (birth != p.birth) return;
                p.prepared = true;
                if (!p.address.empty()) go(p, p.address, p.asked_at);
            },
            [&](IUnknown* handler) { return p.web->AddScriptToExecuteOnDocumentCreated(script.c_str(), handler); });
    }

    // Relie la page au visuel dont Windows nous donne les images, ou l'en détache.
    void plug(Page& p, bool on) {
        if (!p.composition) return;
        HRESULT h = p.composition->SetRootVisualTarget(on ? visual_.get() : nullptr);
        if (FAILED(h)) logf("Navigateur : visuel refusé (%08lx)", (unsigned long)h);
    }

    static void settle(abi::ICoreWebView2* page, bool phone) {
        Com<IUnknown> made;
        Com<abi::ICoreWebView2Settings> settings;
        if (FAILED(page->Settings(made.out())) || FAILED(settings.from(made.get()))) return;
        settings->SetIsStatusBarEnabled(FALSE);
        settings->SetAreDevToolsEnabled(FALSE);
        if (!phone) return;
        settings->SetAreDefaultScriptDialogsEnabled(FALSE);
        settings->SetAreDefaultContextMenusEnabled(FALSE);
        settings->SetIsZoomControlEnabled(FALSE);
    }

    void listen(Page& p, int birth) {
        INT64 token;
        auto alive = [&p, birth] { return birth == p.birth; };
        with<abi::ICoreWebView2WebMessageReceivedEventHandler, Event>(
            [this, &p, alive](IUnknown*, IUnknown* args) {
                Com<abi::ICoreWebView2WebMessageReceivedEventArgs> a;
                LPWSTR text = nullptr;
                if (alive() && SUCCEEDED(a.from(args)) && SUCCEEDED(a->TryGetWebMessageAsString(&text))) on_message(p, narrow(take(text)));
            },
            [&](IUnknown* handler) { return p.web->add_WebMessageReceived(handler, &token); });
        with<abi::ICoreWebView2NavigationCompletedEventHandler, Event>(
            [this, &p, alive](IUnknown*, IUnknown* args) {
                Com<abi::ICoreWebView2NavigationCompletedEventArgs> a;
                BOOL good = TRUE;
                int status = 0;
                if (!alive() || FAILED(a.from(args))) return;
                a->IsSuccess(&good);
                a->WebErrorStatus(&status);
                if (good || status == 14 /* annulée */) return;
                if (status == 9 /* interrompue */ && clock_ms() - p.asked_at < 1500) return;  // la page d'avant, que celle-ci vient de remplacer
                if (p.ready) return logf("Page (%s) : chargement incomplet (WebView2, erreur %d)", p.name, status);  // TikTok est là quand même
                int wait = ++p.failures < 12 ? 5 * p.failures : 60;
                logf("Page (%s) : TikTok ne répond pas (WebView2, erreur %d), nouvel essai dans %d s", p.name, status, wait);
                p.failed = true;
                p.retry_at = clock_ms() + wait * 1000;
                if (&p == &home_) trouble_ = L"TikTok ne répond pas.\nVérifie ta connexion Internet.\n\nNouvel essai…";
            },
            [&](IUnknown* handler) { return p.web->add_NavigationCompleted(handler, &token); });
        with<abi::ICoreWebView2ProcessFailedEventHandler, Event>(
            [this, &p, alive](IUnknown*, IUnknown* args) {
                Com<abi::ICoreWebView2ProcessFailedEventArgs> a;
                int kind = -1;
                if (!alive()) return;
                if (SUCCEEDED(a.from(args))) a->ProcessFailedKind(&kind);
                logf("Navigateur : un de ses processus s'est arrêté (%d, %s)", kind, p.name);
                if (kind == 0) broken_ = true;  // le navigateur entier : on recommence
                else if (kind == 1 || kind == 2) p.retry_at = clock_ms() + 500, p.ready = false;  // la page
            },
            [&](IUnknown* handler) { return p.web->add_ProcessFailed(handler, &token); });
        // Ni fenêtres surgissantes, ni demandes d'autorisation : personne ne pourrait y répondre.
        with<abi::ICoreWebView2NewWindowRequestedEventHandler, Event>(
            [](IUnknown*, IUnknown* args) {
                Com<abi::ICoreWebView2NewWindowRequestedEventArgs> a;
                if (SUCCEEDED(a.from(args))) a->SetHandled(TRUE);
            },
            [&](IUnknown* handler) { return p.web->add_NewWindowRequested(handler, &token); });
        with<abi::ICoreWebView2PermissionRequestedEventHandler, Event>(
            [](IUnknown*, IUnknown* args) {
                Com<abi::ICoreWebView2PermissionRequestedEventArgs> a;
                if (SUCCEEDED(a.from(args))) a->SetState(2 /* refusée */);
            },
            [&](IUnknown* handler) { return p.web->add_PermissionRequested(handler, &token); });
    }
    bool broken_ = false, late_ = false;

    void close_page(Page& p) {
        ++p.birth;
        if (cast_ && p.web) tools(p, L"Page.stopScreencast", "{}");
        if (p.controller) p.controller->Close();
        p.receiver.clear();
        p.web8.clear();
        p.web.clear();
        p.composition.clear();
        p.controller.clear();
        p.making = p.prepared = p.ready = p.visible = p.failed = p.playing = false;
        p.retry_at = 0;
        p.failures = 0;
        p.address.clear();
        p.kind.clear();
        p.view = "wait";
    }

    void forget_browser() {
        logf("Navigateur : redémarrage");
        broken_ = false;
        capture_.stop();
        close_page(side_);
        close_page(home_);
        shown_ = &home_;
        environment_.clear();
        starting_ = false;
        arrived_ = tab_ == kHome;
        note_ = "";
        begin_at_ = clock_ms() + 1000;
        tell_help();
    }

    void go(Page& p, const std::wstring& where, double since = 0) {
        p.ready = p.failed = p.playing = false;
        p.asked_at = since > 0 ? since : clock_ms();
        p.retry_at = 0;
        p.address = where;
        p.view = "wait";
        if (!p.web || !p.prepared) return;  // elle y ira dès qu'elle existera
        HRESULT h = p.web->Navigate(where.c_str());
        if (FAILED(h)) logf("Page (%s) : adresse refusée (%08lx)", p.name, (unsigned long)h);
    }

    void run(Page& p, const std::string& script) {
        if (p.web && p.ready) p.web->ExecuteScript(widen("window.__tt&&__tt(" + script + ")").c_str(), nullptr);
    }
    void send_open(Page& p, int tab, bool keep) {
        char text[120];
        snprintf(text, sizeof text, "'open',{tab:%d,volume:%.2f,muted:%s%s}", tab, volume_ / 100., muted_ ? "true" : "false", keep ? ",keep:true" : "");
        run(p, text);
    }
    // L'accueil garde l'écran le temps qu'un autre onglet arrive, ou dit pourquoi il ne vient pas.
    void send_wait() {
        std::string text = "'wait',{tab:" + std::to_string(tab_);
        if (*note_) text += std::string(",note:'") + note_ + "'";
        run(home_, text + "}");
    }

    void on_message(Page& p, const std::string& text) {
        double now = clock_ms();
        if (text.rfind("ready ", 0) == 0) {
            p.ready = true;
            p.failed = false;
            p.kind = text.substr(6, 20);
            p.ready_at = p.beat_at = now;
            p.failures = 0;
            p.retry_at = 0;
            p.view = "wait";
            if (&p == &home_) trouble_.clear();
            logf("Page (%s) : prête en %.1f s", p.kind.c_str(), (now - p.asked_at) / 1000);
            if (&p == shown_ && !cast_ && !capture_.running()) begin_capture();
            if (&p == shown_ && cast_) begin_cast();
            if (&p != &home_) return;  // (follow_tab s'en occupe)
            if (open_ && !g_window_open) {
                if (tab_ == kHome) send_open(p, kHome, false);
                else send_wait();
            }
        } else if (text.rfind("beat ", 0) == 0) {
            p.beat_at = now;
            p.playing = text == "beat 1";
        } else if (text.rfind("state ", 0) == 0) {
            char view[16] = {};
            int paused = 0, muted = 0, liked = 0;
            if (sscanf(text.c_str(), "state %15s %d %d %d", view, &paused, &muted, &liked) != 4) return;
            p.view = view;
            p.paused = paused, p.muted = muted, p.liked = liked;
            tell_help();
        } else if (text.rfind("me ", 0) == 0) {
            me_ = text.substr(3, 80);
            if (account_ != 1) logf("Compte : connecté");
            account_ = 1;
            tell_help();
        } else if (text == "nobody") {
            if (account_ != 0) logf("Compte : non connecté");
            account_ = 0;
            me_.clear();
            tell_help();
        } else if (text == "key ArrowDown" || text == "key ArrowUp") {
            bool down = text == "key ArrowDown";
            for (const char* type : {"rawKeyDown", "keyUp"}) {
                char json[200];
                snprintf(json, sizeof json, "{\"type\":\"%s\",\"key\":\"%s\",\"code\":\"%s\",\"windowsVirtualKeyCode\":%d}", type, text.c_str() + 4, text.c_str() + 4, down ? 40 : 38);
                tools(p, L"Input.dispatchKeyEvent", json);
            }
        } else if (text == "stuck") {
            logf("Page (%s) : pas d'autre vidéo de ce côté", p.kind.c_str());
        } else if (text.rfind("error", 0) == 0) {
            logf("Page (%s) : %s", p.kind.c_str(), text.substr(0, 120).c_str());
        }
    }

    // ---- les onglets

    void show(Page& p) {
        if (shown_ == &p) return;
        Page& old = *shown_;
        if (cast_) tools(old, L"Page.stopScreencast", "{}");
        plug(old, false);
        see(old, false);
        if (old.web8) old.web8->SetIsMuted(TRUE);
        old.playing = false;
        shown_ = &p;
        plug(p, true);
        see(p, true);
        p.beat_at = clock_ms();
        hush(!open_ || screen_count().pictures == 0);
        if (cast_ && p.ready) begin_cast();
    }

    void next_tab(int way) {
        if (!open_ || g_window_open) return;
        int to = tab_ + way < 0 ? 0 : tab_ + way >= kTabs ? kTabs - 1 : tab_ + way;
        if (to == tab_) return;
        tab_ = to;
        tab_at_ = clock_ms();
        note_ = "";
        run(side_, "'close'");
        arrived_ = to == kHome;
        if (to == kHome) send_open(home_, kHome, true);  // telle qu'on l'avait laissée
        else send_wait();
        show(home_);
        tell_help();
    }

    void say_note(const char* note) {
        if (!strcmp(note_, note)) return;
        note_ = note;
        if (*note) logf("Onglet %d : %s", tab_, !strcmp(note, "login") ? "connexion nécessaire" : !strcmp(note, "net") ? "TikTok ne répond pas" : "indisponible");
        send_wait();
        tell_help();
    }

    // Va, pas à pas, de l'onglet montré à l'onglet voulu. Un joueur qui passe vite d'un bout à l'autre ne charge que le dernier.
    void follow_tab(double now) {
        if (arrived_ || !home_.ready || now - tab_at_ < 250) return;
        if (account_ == 0) return say_note("login");
        if (account_ < 0 && now - home_.ready_at < 2500) return;  // on va savoir
        if (!strcmp(note_, "login")) say_note("");
        std::wstring where = tab_ == kFriends ? L"https://www.tiktok.com/friends" : tab_ == kMessages ? L"https://www.tiktok.com/messages" : L"";
        if (tab_ == kProfile) {
            if (me_.empty()) return now - tab_at_ > 6000 ? say_note(kNotes[tab_]) : void();
            where = L"https://www.tiktok.com/@" + widen(me_);
        }
        bool fresh = side_.tab == tab_ && !side_.address.empty() && now - side_.asked_at < 600000;
        if (!side_.controller) {
            if (!side_.making && now >= side_.retry_at) {
                side_.address = where, side_.tab = tab_, side_.asked_at = now;
                if (FAILED(make(side_))) side_.retry_at = now + 5000, side_.failed = true;
            } else if (side_.failed) say_note("net");
            if (!fresh) side_.address = where, side_.tab = tab_;
            return;
        }
        if (!fresh || (!side_.ready && now - side_.asked_at > 25000) || (side_.retry_at && now >= side_.retry_at)) {
            side_.tab = tab_;
            return go(side_, where);
        }
        if (side_.failed) return say_note("net");
        if (!side_.ready || !side_.prepared) return;
        if (side_.kind == "login") return say_note("login");
        if (side_.kind != kKinds[tab_]) return now - side_.ready_at > 1500 ? say_note(kNotes[tab_]) : void();
        note_ = "";
        arrived_ = true;
        send_open(side_, tab_, tab_ == kFriends);
        show(side_);
        tell_help();
    }
    static constexpr const char* kNotes[kTabs] = {"", "friends", "messages", "profile"};
    static constexpr const char* kKinds[kTabs] = {"feed", "friends", "messages", "profile"};

    // Ce que l'aide du HUD doit dire maintenant.
    void tell_help() {
        std::vector<Act> acts;
        View what = View::Other;
        if (open_ && g_window_open) acts = {Act::Window};
        else if (open_) {
            const Page& p = *shown_;
            std::string view = arrived_ && p.ready ? p.view : "wait";
            what = view == "feed" ? View::Feed : view == "inbox" || view == "profile" ? View::List : view == "chat" ? View::Chat : View::Other;
            if (view == "check") acts = {Act::Verify, Act::Tabs, Act::Quit};
            else {
                if (account_ == 0) acts.push_back(Act::Login);
                if (view == "feed") {
                    for (Act a : {Act::Video, Act::Volume, Act::Tabs, p.paused ? Act::Resume : Act::Pause, p.muted ? Act::Unmute : Act::Mute, p.liked ? Act::Unlike : Act::Like}) acts.push_back(a);
                } else if (view == "inbox") {
                    for (Act a : {Act::Browse, Act::Open, Act::Tabs}) acts.push_back(a);
                } else if (view == "chat" || view == "profile") {
                    for (Act a : {Act::Browse, Act::Tabs}) acts.push_back(a);
                } else acts.push_back(Act::Tabs);
                acts.push_back(view == "chat" ? Act::Back : Act::Quit);
            }
        }
        g_view = what;
        help_show(acts.data(), int(acts.size()), pad_);
    }

    // ---- images données par le navigateur

    void tools(Page& p, const wchar_t* method, const std::string& json) {
        if (p.web) p.web->CallDevToolsProtocolMethod(method, widen(json).c_str(), nullptr);
    }
    void begin_cast() {
        cast_ = true;
        capture_.stop();
        Page& p = *shown_;
        if (!p.web) return;
        if (!p.receiver) {
            Com<IUnknown> made;
            INT64 token;
            if (FAILED(p.web->GetDevToolsProtocolEventReceiver(L"Page.screencastFrame", made.out())) || FAILED(p.receiver.from(made.get()))) return logf("Images : le navigateur n'en donne pas");
            with<abi::ICoreWebView2DevToolsProtocolEventReceivedEventHandler, Event>(
                [this, &p, birth = p.birth](IUnknown*, IUnknown* args) {
                    Com<abi::ICoreWebView2DevToolsProtocolEventReceivedEventArgs> a;
                    LPWSTR json = nullptr;
                    if (birth == p.birth && SUCCEEDED(a.from(args)) && SUCCEEDED(a->ParameterObjectAsJson(&json))) on_cast(p, narrow(take(json)));
                },
                [&](IUnknown* handler) { return p.receiver->add_DevToolsProtocolEventReceived(handler, &token); });
        }
        cast_last_ = clock_ms();
        char json[160];
        snprintf(json, sizeof json, "{\"format\":\"jpeg\",\"quality\":85,\"maxWidth\":%d,\"maxHeight\":%d,\"everyNthFrame\":1}", kWidth, kHeight);
        tools(p, L"Page.enable", "{}");
        tools(p, L"Page.startScreencast", json);
        logf("Images : données par le navigateur");
    }

    static std::vector<uint8_t> unbase64(std::string_view text) {
        std::vector<uint8_t> out;
        out.reserve(text.size() * 3 / 4);
        uint32_t bits = 0;
        int count = 0;
        for (char c : text) {
            int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
            if (v < 0) continue;
            bits = bits << 6 | uint32_t(v);
            if (++count == 4) {
                out.insert(out.end(), {uint8_t(bits >> 16), uint8_t(bits >> 8), uint8_t(bits)});
                bits = 0;
                count = 0;
            }
        }
        if (count == 3) out.insert(out.end(), {uint8_t(bits >> 10), uint8_t(bits >> 2)});
        else if (count == 2) out.push_back(uint8_t(bits >> 4));
        return out;
    }

    void on_cast(Page& p, const std::string& json) {
        size_t id = json.find("\"sessionId\":"), data = json.find("\"data\":\"");
        if (id != std::string::npos) tools(p, L"Page.screencastFrameAck", "{\"sessionId\":" + std::to_string(atoi(json.c_str() + id + 12)) + "}");
        if (data == std::string::npos || &p != shown_) return;
        data += 8;
        size_t end = json.find('"', data);
        if (end == std::string::npos) return;
        cast_last_ = clock_ms();
        ++cast_frames_;
        std::vector<uint8_t> jpeg = unbase64(std::string_view(json).substr(data, end - data));
        if (!images_ && FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_IWICImagingFactory, reinterpret_cast<void**>(images_.out())))) return;
        Com<IWICStream> stream;
        Com<IWICBitmapDecoder> decoder;
        Com<IWICBitmapFrameDecode> frame;
        Com<IWICFormatConverter> converted;
        UINT w = 0, h = 0;
        if (FAILED(images_->CreateStream(stream.out())) || FAILED(stream->InitializeFromMemory(jpeg.data(), DWORD(jpeg.size()))) ||
            FAILED(images_->CreateDecoderFromStream(stream.get(), nullptr, WICDecodeMetadataCacheOnDemand, decoder.out())) || FAILED(decoder->GetFrame(0, frame.out())) ||
            FAILED(images_->CreateFormatConverter(converted.out())) ||
            FAILED(converted->Initialize(frame.get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) ||
            FAILED(converted->GetSize(&w, &h)) || w == 0 || h == 0 || w > 4096 || h > 4096)
            return;
        std::vector<uint8_t> pixels(size_t(w) * h * 4);
        if (SUCCEEDED(converted->CopyPixels(nullptr, w * 4, UINT(pixels.size()), pixels.data())) && p.ready) screen_picture(pixels.data(), w, h, w * 4);
    }

    // ---- surveillance

    void look() {
        double now = clock_ms();
        if (broken_) return forget_browser();
        if (now - placed_at_ > 300) {
            placed_at_ = now;
            place_window();
        }
        if (starting_ && now - begun_at_ > 30000 && !late_) {
            late_ = true;
            logf("Navigateur : toujours pas de réponse au bout de 30 s");
            trouble_ = L"Le navigateur met très longtemps à démarrer…";
        }
        if (begin_at_ && now >= begin_at_) {
            begin_at_ = 0;
            begin();
        }
        if (home_.retry_at && now >= home_.retry_at && !home_.ready) go(home_, home_.address.empty() ? g_config.url : home_.address);
        // La capture se vérifie dès que la page est prête, avant même que le joueur ouvre TikTok.
        bool nothing = capture_.frames == 0 || capture_.empty == capture_.frames;
        if (home_.ready && home_.visible && !cast_ && nothing && now - (home_.ready_at > seen_at_ ? home_.ready_at : seen_at_) > 2500) {
            logf("Images : la capture Windows ne donne rien (%u images, %u vides)", capture_.frames, capture_.empty);
            begin_cast();
        }
        if (!open_ || g_window_open) return;
        follow_tab(now);
        Page& p = *shown_;
        bool pictured = screen_count().pictures != 0;
        if (silent_ == pictured) hush(!pictured);  // pas de son tant qu'il n'y a pas d'image
        if ((!p.ready || !pictured) && now >= dots_at_) {
            dots_at_ = now + 350;
            dots_ = (dots_ + 1) % 4;
            screen_text(trouble_.empty() ? (L"Chargement de TikTok\n" + std::wstring(size_t(dots_), L'•')).c_str() : trouble_.c_str());
        }
        if (!p.ready) {
            if (&p == &home_ && p.prepared && now - p.asked_at > 30000) {
                logf("Page : toujours rien au bout de 30 s, on recommence");
                go(p, g_config.url);
            }
            return;
        }
        if (now < watched_at_) return;
        watched_at_ = now + 250;
        double since = p.ready_at > opened_at_ ? p.ready_at : opened_at_;
        if (seen_at_ > since) since = seen_at_;
        if (!cast_ && now - since > 2500) {
            bool frozen = p.playing && now - p.beat_at < 2500 && now - capture_.last > 2500;
            if (frozen && ++stalls_ <= 2) {
                logf("Images : la capture Windows s'est figée, on la relance");
                begin_capture();
                capture_.last = now;
            } else if (frozen) begin_cast();
        } else if (cast_ && p.playing && now - since > 2500 && now - cast_last_ > 5000) {
            logf("Images : le navigateur n'en envoie plus, on lui redemande");
            begin_cast();
        }
        if (now - p.beat_at > 12000 && now - since > 12000) {
            logf("Page (%s) : bloquée, on la recharge", p.name);
            p.beat_at = now;
            if (&p == &side_) {
                arrived_ = false;
                show(home_);
                send_wait();
                close_page(side_);
            } else go(p, p.address);
        }
    }

    // ---- la fenêtre de connexion

    static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM w, LPARAM l);

    void toggle_window() {
        if (window_) {
            close_window();
            return;
        }
        if (!environment_) {
            begin();
            window_wanted_ = true;
            return;
        }
        window_wanted_ = false;
        HWND game = game_window();
        MONITORINFO m{};
        m.cbSize = sizeof m;
        GetMonitorInfoW(MonitorFromWindow(game, MONITOR_DEFAULTTOPRIMARY), &m);
        int wide = m.rcWork.right - m.rcWork.left, tall = m.rcWork.bottom - m.rcWork.top, w = wide * 6 / 10, h = tall * 8 / 10;
        window_ = CreateWindowExW(WS_EX_TOPMOST, L"TikTokAsiWindow", L"TikTok : connecte-toi ou cherche, puis ferme cette fenêtre (F11) pour revenir au jeu", WS_OVERLAPPEDWINDOW,
                                  m.rcWork.left + (wide - w) / 2, m.rcWork.top + (tall - h) / 2, w, h, nullptr, nullptr, g_self, nullptr);
        if (!window_) return;
        g_window_open = true;
        logf("Fenêtre TikTok ouverte");
        run(home_, "'close'");
        run(side_, "'close'");
        tell_help();
        ShowWindow(window_, SW_SHOW);
        SetForegroundWindow(window_);
        // Devant le jeu, mais pas « toujours devant » : les fenêtres de connexion de Google ou Facebook doivent pouvoir s'ouvrir par-dessus.
        SetWindowPos(window_, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        HRESULT h2 = with<abi::ICoreWebView2CreateCoreWebView2ControllerCompletedHandler, Made>(
            [this, mine = window_](HRESULT error, IUnknown* made) {
                if (window_ != mine) {  // déjà refermée
                    Com<abi::ICoreWebView2Controller> late;
                    if (SUCCEEDED(late.from(made))) late->Close();
                    return;
                }
                if (FAILED(error) || FAILED(window_controller_.from(made))) {
                    logf("Fenêtre TikTok : refusée (%08lx)", (unsigned long)error);
                    return close_window();
                }
                Com<IUnknown> page;
                window_controller_->CoreWebView2(page.out());
                if (FAILED(window_page_.from(page.get()))) return close_window();
                settle(window_page_.get(), false);
                size_window();
                window_controller_->SetIsVisible(TRUE);
                // Sur la page de connexion si elle est nécessaire, sinon là où en est l'accueil.
                std::wstring where = g_config.url;
                LPWSTR source = nullptr;
                if (account_ == 0) where = L"https://www.tiktok.com/login";
                else if (home_.web && SUCCEEDED(home_.web->Source(&source))) {
                    std::wstring now = take(source);
                    if (now.rfind(L"https://", 0) == 0) where = now;
                }
                window_page_->Navigate(where.c_str());
                window_controller_->MoveFocus(0);
            },
            [&](IUnknown* handler) { return environment_->CreateCoreWebView2Controller(window_, handler); });
        if (FAILED(h2)) close_window();
    }
    void size_window() {
        RECT r;
        if (window_ && window_controller_ && GetClientRect(window_, &r)) window_controller_->SetBounds(r);
    }
    void close_window() {
        if (!window_) return;
        HWND window = window_;
        window_ = nullptr;
        std::wstring left;
        LPWSTR source = nullptr;
        if (window_page_ && SUCCEEDED(window_page_->Source(&source))) left = take(source);
        window_page_.clear();
        if (window_controller_) window_controller_->Close();
        window_controller_.clear();
        // (Le jeu d'abord : sinon Windows choisit lui-même quelle fenêtre passe devant.)
        if (HWND game = game_window()) SetForegroundWindow(game);
        DestroyWindow(window);
        g_window_open = false;
        logf("Fenêtre TikTok fermée");
        // Tout repart avec le compte qui vient d'être connecté. L'accueil montre la vidéo ou la recherche laissée dans la fenêtre, s'il y en a une ;
        // un autre onglet revient de lui-même (follow_tab).
        bool watch = false;
        for (const wchar_t* part : {L"/video/", L"/photo/", L"/search", L"/tag/", L"/music/", L"/explore", L"/following"}) watch |= left.find(part) != std::wstring::npos;
        close_page(side_);
        show(home_);
        account_ = -1;
        me_.clear();
        note_ = "";
        arrived_ = tab_ == kHome;
        away_ = watch && left.find(L".tiktok.com/") != std::wstring::npos;
        go(home_, away_ ? left : g_config.url);
        opened_at_ = tab_at_ = clock_ms();
        tell_help();
    }
    bool window_wanted_ = false;
    bool away_ = false;         // l'accueil montre autre chose que « Pour toi »
    double toggled_at_ = -1e9;

    // ---- ce qu'on lui demande

    void see(Page& p, bool on) {
        if (p.controller && p.visible != on) {
            p.controller->SetIsVisible(on);
            p.visible = on;
            if (on) seen_at_ = clock_ms();
        }
    }
    void hush(bool on) {
        silent_ = on;
        if (shown_->web8) shown_->web8->SetIsMuted(on);
    }

    void obey(Ask ask) {
#ifdef BAVARD
        logf("  [demande %d ; ouvert %d, page prête %d, onglet %d, montré %d, vue %s, fenêtre %p]", int(ask), open_, shown_->ready, tab_, arrived_, shown_->view.c_str(), (void*)window_);
#endif
        Page& p = *shown_;
        bool here = open_ && arrived_ && !g_window_open, feed = here && p.view == "feed";
        switch (ask) {
            case Ask::Prepare:
                place_window();
                begin();
                see(home_, true);
                break;
            case Ask::OpenPad:
            case Ask::OpenKeys:
                open_ = true;
                pad_ = ask == Ask::OpenPad;
                tab_ = kHome;  // toujours l'accueil d'abord
                arrived_ = true;
                note_ = "";
                show(home_);
                opened_at_ = home_.beat_at = clock_ms();
                dots_at_ = 0;
                if (begin_at_) begin_at_ = opened_at_;  // le joueur attend : on n'attend plus
                if (home_.retry_at) home_.retry_at = opened_at_;
                place_window();
                begin();
                see(home_, true);
                hush(screen_count().pictures == 0);
                send_open(home_, kHome, false);
                tell_help();
                break;
            case Ask::Close:
                open_ = home_.playing = side_.playing = false;
                run(side_, "'close'");
                run(home_, "'close',{home:true}");
                show(home_);
                hush(true);
                tab_ = kHome;
                arrived_ = true;
                note_ = "";
                if (away_) {
                    away_ = false;
                    go(home_, g_config.url);
                }
                tell_help();
                break;
            case Ask::Rest:
                if (open_ || window_) break;
                close_page(side_);
                see(home_, false);
                break;
            case Ask::Window:
                // (Des appuis arrivés pendant qu'elle s'ouvrait ou se fermait ne comptent pas.)
                if (clock_ms() - toggled_at_ > 400) toggle_window();
                toggled_at_ = clock_ms();
                break;
            case Ask::NextTab: next_tab(1); break;
            case Ask::PreviousTab: next_tab(-1); break;
            case Ask::Next: if (here) run(p, "'next'"); break;
            case Ask::Previous: if (here) run(p, "'previous'"); break;
            case Ask::Pause: if (here) run(p, "'pause'"); break;
            case Ask::Back: if (here) run(p, "'back'"); break;
            case Ask::Like: if (feed) run(p, "'like'"); break;
            case Ask::Mute:
                if (!feed) break;
                muted_ = !muted_;
                run(p, muted_ ? "'mute',true" : "'mute',false");
                break;
            case Ask::Louder:
            case Ask::Quieter: {
                if (!feed) break;
                volume_ += ask == Ask::Louder ? 5 : -5;
                volume_ = volume_ < 0 ? 0 : volume_ > 100 ? 100 : volume_;
                muted_ = false;
                char text[40];
                snprintf(text, sizeof text, "'volume',%.2f", volume_ / 100.);
                run(p, text);
                break;
            }
            case Ask::UsesPad:
            case Ask::UsesKeys:
                pad_ = ask == Ask::UsesPad;
                tell_help();
                break;
        }
    }

public:
    static Web* self;

    void live() {
        if (auto aware = function<HANDLE(WINAPI*)(HANDLE)>(GetModuleHandleW(L"user32.dll"), "SetThreadDpiAwarenessContext")) aware(HANDLE(-4) /* par écran, v2 */);
        volume_ = g_config.volume;
        folder_ = g_paths.data + L"\\WebView2";
        bool runtime = g_ro.load();
        HRESULT h = runtime ? g_ro.initialize(0 /* un seul fil */) : CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        if (!make_window()) return logf("Navigateur : pas de fenêtre (erreur %lu)", GetLastError());
        h = runtime ? compose() : E_NOTIMPL;
        composed_ = SUCCEEDED(h);
        if (!composed_) logf("Images : composition Windows impossible (%08lx), le navigateur les donnera lui-même", (unsigned long)h);
        cast_ = !composed_ || g_config.chrome_images;
        begin_capture();
        for (;;) {
            bool coming = capture_.pump(shown_->ready && !g_window_open);
            MsgWaitForMultipleObjectsEx(1, &g_wake, coming ? 2 : open_ ? 5 : 40, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            MSG m;
            while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&m);
                DispatchMessageW(&m);
            }
            std::vector<Ask> asked;
            AcquireSRWLockExclusive(&g_lock);
            asked.swap(*g_asked);
            ReleaseSRWLockExclusive(&g_lock);
            for (Ask ask : asked) obey(ask);
            if (window_wanted_ && environment_) toggle_window();
            look();
        }
    }
};
Web* Web::self = nullptr;

LRESULT CALLBACK Web::window_proc(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (self && window == self->window_) {
        if (message == WM_CLOSE) return self->close_window(), 0;
        if (message == WM_SIZE) self->size_window();
        if ((message == WM_MOVE || message == WM_MOVING) && self->window_controller_) self->window_controller_->NotifyParentWindowPositionChanged();
        if (message == WM_SETFOCUS && self->window_controller_) return self->window_controller_->MoveFocus(0), 0;
    }
    return DefWindowProcW(window, message, w, l);
}

DWORD WINAPI web_thread(void*) {
    Web::self = new Web;
    Web::self->live();
    return 0;
}

}  // namespace

void web_ask(Ask what) {
    AcquireSRWLockExclusive(&g_lock);
    bool first = !g_asked;
    if (first) {
        g_asked = new std::vector<Ask>;
        g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    }
    if (g_asked->size() < 64) g_asked->push_back(what);
    ReleaseSRWLockExclusive(&g_lock);
    if (first) {
        HANDLE thread = CreateThread(nullptr, 0, web_thread, nullptr, 0, nullptr);
        if (thread) CloseHandle(thread);
    }
    SetEvent(g_wake);
}

bool web_window_open() { return g_window_open; }
View web_view() { return g_view; }
