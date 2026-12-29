// L'aide affichée dans le HUD du jeu, en bas à droite : son dessin (hud.cpp). Rien ici ne dépend de Windows : test/hud s'en sert tel quel.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

enum class Sign : uint8_t { Cross, Circle, Square, Triangle, UpDown, LeftRight, L1, R1, A, B, X, Y, LB, RB, Key, KeyUp, KeyDown, KeyLeft, KeyRight };
enum class Pictures : uint8_t { PlayStation, Xbox, Keys };  // ce que le joueur a en main

struct Mark {
    Sign sign;
    std::u16string label;  // Key seulement : ce qui est écrit sur la touche
};
struct HelpLine {
    std::u16string text;
    std::vector<Mark> marks;  // de gauche à droite
    bool operator==(const HelpLine& o) const {
        if (text != o.text || marks.size() != o.marks.size()) return false;
        for (size_t i = 0; i < marks.size(); ++i)
            if (marks[i].sign != o.marks[i].sign || marks[i].label != o.marks[i].label) return false;
        return true;
    }
};

// Où le jeu met ses propres indications : centre du dernier pictogramme, écart entre deux lignes, et l'unité, 1/1440 de la hauteur de l'écran.
struct Anchor {
    double x = 0, y = 0, pitch = 0, unit = 0;
    int lines = 3;       // lignes du jeu, à remplacer
    double reach = 0;    // largeur de la plus longue, depuis x vers la gauche
};
Anchor usual_anchor(int width, int height);

// Un morceau d'image prêt à copier : RGBA, couleurs multipliées par leur transparence. Transparent partout où il n'y a rien.
struct Strip {
    int x = 0, y = 0, width = 0, height = 0;
    std::vector<uint8_t> pixels;
};
std::vector<Strip> draw_help(const std::vector<HelpLine>& lines, const Anchor& at, int width, int height);

// Retrouve les indications du jeu dans un morceau de son interface (RGBA, `left`, `top` : sa place dans l'interface entière).
struct Found {
    bool good = false;
    Anchor anchor;
    Pictures pictures = Pictures::PlayStation;
};
Found find_hints(const uint8_t* pixels, size_t pitch, int left, int top, int width, int height, int plane_width, int plane_height);
