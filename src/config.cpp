#include "common.hpp"

#include <cstdlib>

Config g_config;

static FILETIME g_stamp{};

static std::string_view trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return s;
}

static std::string lower(std::string_view s) {
    std::string out(s);
    for (char& c : out)
        if (c >= 'A' && c <= 'Z') c = char(c + 32);
    return out;
}

// Un commentaire commence par ';' ou '#' en début de ligne ou après un espace : les adresses gardent les leurs.
static std::string_view without_comment(std::string_view s) {
    for (size_t i = 0; i < s.size(); ++i)
        if ((s[i] == ';' || s[i] == '#') && (i == 0 || s[i - 1] == ' ' || s[i - 1] == '\t')) return s.substr(0, i);
    return s;
}

uint32_t parse_key(std::string_view name) {
    struct Named { const char* name; uint8_t vk; };
    static const Named names[] = {
        {"up", VK_UP}, {"haut", VK_UP}, {"down", VK_DOWN}, {"bas", VK_DOWN}, {"left", VK_LEFT}, {"gauche", VK_LEFT},
        {"right", VK_RIGHT}, {"droite", VK_RIGHT}, {"space", VK_SPACE}, {"espace", VK_SPACE}, {"backspace", VK_BACK},
        {"retour", VK_BACK}, {"enter", VK_RETURN}, {"entree", VK_RETURN}, {"tab", VK_TAB}, {"esc", VK_ESCAPE},
        {"escape", VK_ESCAPE}, {"echap", VK_ESCAPE}, {"insert", VK_INSERT}, {"inser", VK_INSERT}, {"delete", VK_DELETE},
        {"suppr", VK_DELETE}, {"home", VK_HOME}, {"debut", VK_HOME}, {"end", VK_END}, {"fin", VK_END},
        {"pageup", VK_PRIOR}, {"pageprec", VK_PRIOR}, {"pagedown", VK_NEXT}, {"pagesuiv", VK_NEXT}, {"mouse4", VK_XBUTTON1},
        {"souris4", VK_XBUTTON1}, {"mouse5", VK_XBUTTON2}, {"souris5", VK_XBUTTON2}, {"num+", VK_ADD}, {"num-", VK_SUBTRACT},
        {"num*", VK_MULTIPLY}, {"num/", VK_DIVIDE},
    };
    uint32_t key = 0;
    std::string rest = lower(trim(name));
    for (const char* accent : {"\xC3\xA9", "\xC3\xA8", "\xC3\x89", "\xC3\x88"})  // Échap, Début, Entrée...
        for (size_t at; (at = rest.find(accent)) != std::string::npos;) rest.replace(at, 2, "e");
    for (;;) {
        size_t plus = rest.find('+', 1);
        if (plus == std::string::npos || plus + 1 >= rest.size()) break;  // « num+ » n'est pas une combinaison
        std::string part(trim(std::string_view(rest).substr(0, plus)));
        if (part == "ctrl") key |= kCtrl;
        else if (part == "shift" || part == "maj") key |= kShift;
        else if (part == "alt") key |= kAlt;
        else return 0;
        rest = std::string(trim(std::string_view(rest).substr(plus + 1)));
    }
    if (rest.size() == 1 && ((rest[0] >= 'a' && rest[0] <= 'z') || (rest[0] >= '0' && rest[0] <= '9')))
        return key | uint32_t(rest[0] >= 'a' ? rest[0] - 32 : rest[0]);
    if (rest.size() == 4 && rest.compare(0, 3, "num") == 0 && rest[3] >= '0' && rest[3] <= '9') return key | uint32_t(VK_NUMPAD0 + rest[3] - '0');
    if (rest.size() >= 2 && rest.size() <= 3 && rest[0] == 'f' && rest[1] >= '1' && rest[1] <= '9' &&
        (rest.size() == 2 || (rest[2] >= '0' && rest[2] <= '9'))) {
        int n = atoi(rest.c_str() + 1);
        if (n >= 1 && n <= 24) return key | uint32_t(VK_F1 + n - 1);
    }
    if (rest.size() > 2 && rest[0] == '0' && rest[1] == 'x') {
        long n = strtol(rest.c_str(), nullptr, 16);
        if (n > 0 && n < 256) return key | uint32_t(n);
    }
    for (const Named& n : names)
        if (rest == n.name) return key | n.vk;
    return 0;
}

bool KeySet::down() const {
    auto held = [](int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; };
    for (const auto& slot : keys) {
        uint32_t k = slot.load(std::memory_order_relaxed);
        if (k == 0) return false;
        if (held(int(k & 0xff)) && (!(k & kCtrl) || held(VK_CONTROL)) && (!(k & kShift) || held(VK_SHIFT)) && (!(k & kAlt) || held(VK_MENU))) return true;
    }
    return false;
}

static void set_keys(KeySet& set, std::string_view value, const char* name) {
    uint32_t found[4]{};
    size_t count = 0;
    std::string text = lower(trim(value));
    if (text != "aucune" && text != "none" && !text.empty()) {
        std::string_view rest = text;
        while (!rest.empty()) {
            size_t comma = rest.find(',');
            std::string_view one = trim(rest.substr(0, comma));
            uint32_t key = parse_key(one);
            if (key == 0) logf("TikTok.ini : touche inconnue pour %s : \"%.*s\"", name, int(one.size()), one.data());
            else if (count < 4) found[count++] = key;
            if (comma == std::string_view::npos) break;
            rest.remove_prefix(comma + 1);
        }
        if (count == 0) return;  // rien de lisible : la touche d'avant reste
    }
    for (size_t i = 0; i < 4; ++i) set.keys[i].store(found[i], std::memory_order_relaxed);
}

static bool is_on(std::string_view value) {
    std::string v = lower(trim(value));
    return v == "1" || v == "oui" || v == "on" || v == "true" || v == "yes" || v == "vrai";
}

static std::wstring ini() { return g_paths.home + L"TikTok.ini"; }

static FILETIME stamp_of(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA d{};
    GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d);
    return d.ftLastWriteTime;
}

static bool read_text(const std::wstring& path, std::string& text) {
    if (!read_file(path, text, 256 * 1024)) return false;
    if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) text.erase(0, 3);
    if (text.size() >= 2 && uint8_t(text[0]) == 0xFF && uint8_t(text[1]) == 0xFE) {  // Bloc-notes, « Unicode »
        std::wstring wide(reinterpret_cast<const wchar_t*>(text.data() + 2), (text.size() - 2) / 2);
        text = narrow(wide);
    }
    return true;
}

void config_load(bool first) {
    if (first) {
        g_config.url = L"https://www.tiktok.com/foryou";
        g_config.open.keys[0] = VK_F7;
        g_config.next.keys[0] = VK_DOWN;
        g_config.previous.keys[0] = VK_UP;
        g_config.louder.keys[0] = VK_RIGHT;
        g_config.quieter.keys[0] = VK_LEFT;
        g_config.pause.keys[0] = VK_SPACE;
        g_config.mute.keys[0] = 'M';
        g_config.like.keys[0] = 'L';
        g_config.close.keys[0] = VK_BACK;
        g_config.window.keys[0] = VK_F11;
        g_config.next_tab.keys[0] = VK_NEXT;
        g_config.previous_tab.keys[0] = VK_PRIOR;
        if (!is_file(ini()) && !write_file(ini(), resource(kSettings))) logf("TikTok.ini : impossible à créer (erreur %lu), réglages par défaut", GetLastError());
    }
    g_stamp = stamp_of(ini());
    std::string text;
    if (!read_text(ini(), text)) return;
    std::string_view rest = text;
    while (!rest.empty()) {
        size_t end = rest.find('\n');
        std::string_view line = trim(without_comment(rest.substr(0, end)));
        rest = end == std::string_view::npos ? std::string_view{} : rest.substr(end + 1);
        size_t equals = line.find('=');
        if (line.empty() || line.front() == '[' || equals == std::string_view::npos) continue;
        std::string key = lower(trim(line.substr(0, equals)));
        std::string_view value = trim(line.substr(equals + 1));
        struct Named { const char* name; KeySet& set; };
        const Named keys[] = {
            {"openkey", g_config.open}, {"nextkey", g_config.next}, {"previouskey", g_config.previous}, {"louderkey", g_config.louder}, {"quieterkey", g_config.quieter},
            {"playpausekey", g_config.pause}, {"mutekey", g_config.mute}, {"likekey", g_config.like}, {"closekey", g_config.close}, {"windowkey", g_config.window},
            {"nexttabkey", g_config.next_tab}, {"previoustabkey", g_config.previous_tab},
        };
        bool known = false;
        for (const Named& k : keys)
            if (key == k.name) {
                set_keys(k.set, value, k.name);
                known = true;
            }
        if (known) continue;
        if (key == "enabled") g_config.enabled = is_on(value);
        else if (key == "pad") g_config.pad = is_on(value);
        else if (key == "help") g_config.help = is_on(value);
        else if (key == "openwithphone") g_config.open_with_phone = is_on(value);
        else if (key == "symbols") {
            std::string v = lower(value);
            g_config.symbols = v.rfind("play", 0) == 0 || v == "ps" ? 1 : v.rfind("xbox", 0) == 0 ? 2 : 0;
        } else if (key == "images") g_config.chrome_images = lower(value) == "navigateur";
        else if (key == "volume") {
            int v = atoi(std::string(value).c_str());
            g_config.volume = v < 0 ? 0 : v > 100 ? 100 : v;
        } else if (key == "url") {
            if (!first || value.empty()) continue;
            if (value.rfind("https://", 0) == 0 && value.size() < 1000) g_config.url = widen(value);
            else logf("TikTok.ini : Url doit commencer par https:// ; page habituelle gardée");
        } else {
            logf("TikTok.ini : réglage inconnu : %s", key.c_str());
        }
    }
    if (!first) logf("TikTok.ini relu");
}

bool config_changed() {
    FILETIME now = stamp_of(ini());
    return (now.dwLowDateTime || now.dwHighDateTime) && CompareFileTime(&now, &g_stamp) != 0;
}
