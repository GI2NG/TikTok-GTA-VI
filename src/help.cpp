// Ce que dit l'aide du HUD : les mots, et le bouton ou la touche de chaque commande.
#include "common.hpp"

#include "hud.hpp"

namespace {

// Le nom d'une touche, comme il est écrit dessus. `sign` : une flèche a son dessin.
Mark mark_of(const KeySet& set, Sign otherwise = Sign::Key) {
    uint32_t k = set.keys[0].load(std::memory_order_relaxed);
    switch (k) {
        case 0: return {otherwise, u""};  // aucune touche
        case VK_UP: return {Sign::KeyUp, u""};
        case VK_DOWN: return {Sign::KeyDown, u""};
        case VK_LEFT: return {Sign::KeyLeft, u""};
        case VK_RIGHT: return {Sign::KeyRight, u""};
        default: break;
    }
    std::u16string text;
    if (k & kCtrl) text += u"CTRL ";
    if (k & kShift) text += u"MAJ ";
    if (k & kAlt) text += u"ALT ";
    uint32_t vk = k & 0xff;
    static const struct { uint32_t vk; const char16_t* name; } names[] = {
        {VK_UP, u"HAUT"}, {VK_DOWN, u"BAS"}, {VK_LEFT, u"GAUCHE"}, {VK_RIGHT, u"DROITE"}, {VK_SPACE, u"ESPACE"}, {VK_BACK, u"RETOUR"}, {VK_RETURN, u"ENTRÉE"},
        {VK_TAB, u"TAB"}, {VK_ESCAPE, u"ÉCHAP"}, {VK_INSERT, u"INSER"}, {VK_DELETE, u"SUPPR"}, {VK_HOME, u"DÉBUT"}, {VK_END, u"FIN"}, {VK_PRIOR, u"PG PRÉC"},
        {VK_NEXT, u"PG SUIV"}, {VK_XBUTTON1, u"SOURIS 4"}, {VK_XBUTTON2, u"SOURIS 5"}, {VK_ADD, u"NUM PLUS"}, {VK_SUBTRACT, u"NUM MOINS"}, {VK_MULTIPLY, u"NUM FOIS"},
        {VK_DIVIDE, u"NUM DIVISÉ"},
    };
    for (const auto& n : names)
        if (vk == n.vk) return {Sign::Key, text + n.name};
    auto number = [](uint32_t n) { return n < 10 ? std::u16string(1, char16_t(u'0' + n)) : std::u16string{char16_t(u'0' + n / 10), char16_t(u'0' + n % 10)}; };
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) text += char16_t(vk);
    else if (vk >= VK_F1 && vk <= VK_F24) text += u"F" + number(vk - VK_F1 + 1);
    else if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) text += u"NUM " + number(vk - VK_NUMPAD0);
    else {
        wchar_t name[32];
        int size = GetKeyNameTextW(LONG(MapVirtualKeyW(vk, 0) << 16), name, 32);
        for (int i = 0; i < size; ++i) text += char16_t(reinterpret_cast<uintptr_t>(CharUpperW(reinterpret_cast<LPWSTR>(uintptr_t(uint16_t(name[i]))))));
    }
    return {Sign::Key, text};
}

}  // namespace

HelpLine help_line(Act act, Pictures pictures) {
    const Config& c = g_config;
    // Un seul jeu de symboles à la fois : PlayStation, Xbox, ou les touches du clavier.
    auto one = [&](Sign playstation, Sign xbox, const KeySet& key) -> std::vector<Mark> {
        return {pictures == Pictures::PlayStation ? Mark{playstation, u""} : pictures == Pictures::Xbox ? Mark{xbox, u""} : mark_of(key)};
    };
    auto two = [&](Sign both, const KeySet& a, const KeySet& b) -> std::vector<Mark> {
        if (pictures == Pictures::Keys) return {mark_of(a), mark_of(b)};
        return {{both, u""}};
    };
    switch (act) {
        case Act::Login: return {u"SE CONNECTER", {mark_of(c.window)}};
        case Act::Verify: return {u"VÉRIFICATION", {mark_of(c.window)}};
        case Act::Window: return {u"FERMER LA FENÊTRE", {mark_of(c.window)}};
        case Act::Video: return {u"VIDÉO", two(Sign::UpDown, c.previous, c.next)};
        case Act::Browse: return {u"PARCOURIR", two(Sign::UpDown, c.previous, c.next)};
        case Act::Volume: return {u"VOLUME", two(Sign::LeftRight, c.quieter, c.louder)};
        case Act::Tabs:
            if (pictures == Pictures::Keys) return {u"ONGLETS", {mark_of(c.previous_tab), mark_of(c.next_tab)}};
            return {u"ONGLETS", {{pictures == Pictures::Xbox ? Sign::LB : Sign::L1, u""}, {pictures == Pictures::Xbox ? Sign::RB : Sign::R1, u""}}};
        case Act::Pause: return {u"PAUSE", one(Sign::Cross, Sign::A, c.pause)};
        case Act::Resume: return {u"REPRENDRE", one(Sign::Cross, Sign::A, c.pause)};
        case Act::Open: return {u"OUVRIR", one(Sign::Cross, Sign::A, c.pause)};
        case Act::Mute: return {u"COUPER LE SON", one(Sign::Square, Sign::X, c.mute)};
        case Act::Unmute: return {u"RÉTABLIR LE SON", one(Sign::Square, Sign::X, c.mute)};
        case Act::Like: return {u"J'AIME", one(Sign::Triangle, Sign::Y, c.like)};
        case Act::Unlike: return {u"RETIRER LE J'AIME", one(Sign::Triangle, Sign::Y, c.like)};
        case Act::Back: return {u"RETOUR", one(Sign::Circle, Sign::B, c.close)};
        case Act::Quit: break;
    }
    return {u"QUITTER", one(Sign::Circle, Sign::B, c.close)};
}
