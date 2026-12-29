// Le dessin de l'aide : des lettres blanches cernées de noir et des pictogrammes, comme ceux du jeu.
//
// Mesures prises sur une capture du jeu en 2560x1440 (une unité = un pixel de cette capture) : capitales de 24,3, contour de 2,25, rond blanc de
// 36,3 de diamètre dans un anneau noir de 1,85, lignes tous les 69,5, centre des ronds à 71,4 du bord droit, dernier rond à 57 du bas.
//
// Chaque ligne est peinte agrandie, point par point, dans quatre couleurs (rien, noir, blanc, gris), puis réduite : les bords sont donc lisses.
#include "hud.hpp"

#include <algorithm>
#include <cmath>

#include "font.hpp"

namespace {

constexpr int kFine = 5;  // points par pixel, dans chaque sens
constexpr double kPi = 3.14159265358979323846;
enum : uint8_t { kNothing, kBlack, kWhite, kGrey };
constexpr int kLevel[] = {0, 0, 249, 140};

struct Point { double x, y; };
using Outline = std::vector<std::vector<Point>>;

// ---- formes ---------------------------------------------------------------------------------------

void add_curve(std::vector<Point>& to, Point by, Point end) {
    Point from = to.back();
    for (int i = 1; i <= 8; ++i) {
        double t = i / 8., u = 1 - t;
        to.push_back({u * u * from.x + 2 * u * t * by.x + t * t * end.x, u * u * from.y + 2 * u * t * by.y + t * t * end.y});
    }
}

std::vector<Point> round_shape(double x, double y, double radius, bool hole = false) {
    std::vector<Point> out;
    constexpr int n = 96;
    for (int i = 0; i < n; ++i) {
        double a = 2 * kPi * (hole ? n - i : i) / n;
        out.push_back({x + radius * std::cos(a), y + radius * std::sin(a)});
    }
    return out;
}

// Un rectangle dont chaque coin a son arrondi : haut gauche, haut droit, bas droit, bas gauche.
std::vector<Point> box_shape(double l, double t, double r, double b, double tl, double tr, double br, double bl) {
    std::vector<Point> out;
    auto corner = [&](double cx, double cy, double radius, double from) {
        for (int i = 0; i <= 12; ++i) {
            double a = from + kPi / 2 * i / 12;
            out.push_back({cx + radius * std::cos(a), cy + radius * std::sin(a)});
        }
    };
    corner(l + tl, t + tl, tl, kPi);
    corner(r - tr, t + tr, tr, kPi * 1.5);
    corner(r - br, b - br, br, 0);
    corner(l + bl, b - bl, bl, kPi / 2);
    return out;
}

const Letter* letter(char16_t c) {
    if (c == u'\u2019') c = u'\'';
    for (const Letter& l : kLetters)
        if (l.code == c) return &l;
    return nullptr;
}

// Un texte sans crénage, comme dans le jeu. Rend sa largeur.
double text_shape(const std::u16string& text, double x, double baseline, double capital, double wide, double between, Outline* out) {
    double k = capital / kCapital, at = x;
    for (size_t i = 0; i < text.size(); ++i) {
        const Letter* l = letter(text[i]);
        if (!l) continue;
        for (int n = l->from, end = l->from + l->count; out && n < end;) {
            auto p = [&](int j) { return Point{at + kStrokes[j] * k * wide, baseline - kStrokes[j + 1] * k}; };
            int op = kStrokes[n++];
            if (op == 0) out->push_back({p(n)}), n += 2;
            else if (op == 1) out->back().push_back(p(n)), n += 2;
            else add_curve(out->back(), p(n), p(n + 2)), n += 4;
        }
        at += l->advance * k * wide + (i + 1 < text.size() ? between : 0);
    }
    return at - x;
}

// ---- la feuille où l'on peint une ligne -------------------------------------------------------------

class Sheet {
    int w_, h_;                   // en points fins
    std::vector<uint8_t> paint_;  // couleurs
    std::vector<uint8_t> mask_;
    int l_ = 0, t_ = 0, r_ = 0, b_ = 0;  // ce que le masque occupe

public:
    Sheet(int width, int height) : w_(width * kFine), h_(height * kFine), paint_(size_t(w_) * h_), mask_(size_t(w_) * h_) {}

    // Remplit le masque (règle « non nul » : un contour à l'envers fait un trou).
    void shape(const Outline& outline) {
        for (int y = t_; y < b_; ++y) std::fill_n(mask_.begin() + size_t(y) * w_ + l_, r_ - l_, uint8_t(0));
        double x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9;
        for (const auto& c : outline)
            for (Point p : c) x0 = std::min(x0, p.x), y0 = std::min(y0, p.y), x1 = std::max(x1, p.x), y1 = std::max(y1, p.y);
        l_ = std::clamp(int(std::floor(x0 * kFine)), 0, w_), r_ = std::clamp(int(std::ceil(x1 * kFine)) + 1, l_, w_);
        t_ = std::clamp(int(std::floor(y0 * kFine)), 0, h_), b_ = std::clamp(int(std::ceil(y1 * kFine)) + 1, t_, h_);
        struct Cross { double x; int way; };
        std::vector<Cross> cross;
        for (int y = t_; y < b_; ++y) {
            double at = (y + .5) / kFine;
            cross.clear();
            for (const auto& c : outline)
                for (size_t i = 0; i < c.size(); ++i) {
                    Point a = c[i], b = c[(i + 1) % c.size()];
                    if ((a.y <= at) == (b.y <= at)) continue;
                    cross.push_back({a.x + (b.x - a.x) * (at - a.y) / (b.y - a.y), a.y <= at ? 1 : -1});
                }
            std::sort(cross.begin(), cross.end(), [](Cross a, Cross b) { return a.x < b.x; });
            int inside = 0;
            for (size_t i = 0; i + 1 < cross.size(); ++i) {
                inside += cross[i].way;
                if (!inside) continue;
                int from = std::clamp(int(std::ceil(cross[i].x * kFine - .5)), 0, w_), to = std::clamp(int(std::ceil(cross[i + 1].x * kFine - .5)), 0, w_);
                for (int x = from; x < to; ++x) mask_[size_t(y) * w_ + x] = 1;
            }
        }
    }

    void fill(uint8_t colour) {
        for (int y = t_; y < b_; ++y)
            for (int x = l_; x < r_; ++x)
                if (mask_[size_t(y) * w_ + x]) paint_[size_t(y) * w_ + x] = colour;
    }

    // Le masque élargi de `by` pixels de tous côtés, à bords ronds.
    void around(uint8_t colour, double by) {
        double radius = by * kFine;
        int far = int(std::ceil(radius)), l = std::max(0, l_ - far), r = std::min(w_, r_ + far), wide = r - l;
        if (wide <= 0 || b_ <= t_) return;
        // Pour chaque point, à quelle distance est le plus proche point du masque sur sa ligne.
        std::vector<uint8_t> near(size_t(wide) * size_t(b_ - t_));
        for (int y = t_; y < b_; ++y) {
            uint8_t* line = &near[size_t(y - t_) * wide];
            int since = 255;
            for (int x = 0; x < wide; ++x) line[x] = uint8_t(since = mask_[size_t(y) * w_ + l + x] ? 0 : std::min(255, since + 1));
            since = 255;
            for (int x = wide; x-- > 0;) line[x] = uint8_t(std::min<int>(line[x], since = line[x] == 0 ? 0 : std::min(255, since + 1)));
        }
        std::vector<uint8_t> in(static_cast<size_t>(wide));
        for (int y = std::max(0, t_ - far); y < std::min(h_, b_ + far); ++y) {
            std::fill(in.begin(), in.end(), uint8_t(0));
            for (int d = -far; d <= far; ++d) {
                int from = y + d;
                double left = radius * radius - double(d) * d;
                if (from < t_ || from >= b_ || left < 0) continue;
                uint8_t half = uint8_t(std::min(254., std::floor(std::sqrt(left))));
                const uint8_t* line = &near[size_t(from - t_) * wide];
                for (int x = 0; x < wide; ++x) in[size_t(x)] |= uint8_t(line[x] <= half);
            }
            uint8_t* to = &paint_[size_t(y) * w_ + l];
            for (int x = 0; x < wide; ++x)
                if (in[size_t(x)]) to[x] = colour;
        }
    }

    void reduce(std::vector<uint8_t>& out) const {
        int w = w_ / kFine, h = h_ / kFine;
        out.assign(size_t(w) * h * 4, 0);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                int covered = 0, light = 0;
                for (int j = 0; j < kFine; ++j) {
                    const uint8_t* p = &paint_[size_t(y * kFine + j) * w_ + x * kFine];
                    for (int i = 0; i < kFine; ++i) covered += p[i] != 0, light += kLevel[p[i]];
                }
                constexpr int all = kFine * kFine;
                uint8_t* p = &out[(size_t(y) * w + x) * 4];
                p[0] = p[1] = p[2] = uint8_t((light + all / 2) / all);
                p[3] = uint8_t((covered * 255 + all / 2) / all);
            }
    }
};

// ---- les pictogrammes -------------------------------------------------------------------------------

constexpr double kDisc = 18.15, kRing = 1.85, kFull = kDisc + kRing;  // rayon du rond blanc, anneau noir
constexpr double kEdge = 2.25, kCapitalSize = 24.3, kWide = 1.02, kBetween = 1.1, kTextRight = 34.9;

// Largeur d'une touche de clavier, selon ce qui est écrit dessus.
double key_half(const Mark& m) {
    if (m.sign != Sign::Key) return kFull;
    return std::max(kFull, text_shape(m.label, 0, 0, 14, 1, .8, nullptr) / 2 + 8 + kRing);
}
double half_of(const Mark& m) { return m.sign >= Sign::Key ? key_half(m) : kFull; }

void centred(const std::u16string& text, double x, double y, double capital, double u, Outline& out) {
    double w = text_shape(text, 0, 0, capital * u, 1, .6 * u, nullptr);
    text_shape(text, x - w / 2, y + capital * u / 2, capital * u, 1, .6 * u, &out);
}

void draw_mark(Sheet& s, const Mark& m, double x, double y, double u) {
    auto disc = [&] {
        s.shape({round_shape(x, y, kDisc * u)});
        s.around(kBlack, kRing * u);
        s.fill(kWhite);
    };
    auto cap = [&](double half, double tall, double top, double bottom) {
        s.shape({box_shape(x - half * u, y - tall * u, x + half * u, y + tall * u, top * u, top * u, bottom * u, bottom * u)});
        s.around(kBlack, kRing * u);
        s.fill(kWhite);
    };
    auto black = [&](const Outline& o) { s.shape(o), s.fill(kBlack); };
    Outline o;
    switch (m.sign) {
        case Sign::Cross: {
            disc();
            double a = 10.6 * u, b = 2.02 * u * std::sqrt(2.);
            for (int turn : {1, -1}) {
                std::vector<Point> bar = {{x - a, y - turn * (a - b)}, {x - a + b, y - turn * a}, {x + a, y + turn * (a - b)}, {x + a - b, y + turn * a}};
                if (turn < 0) std::reverse(bar.begin(), bar.end());
                o.push_back(bar);
            }
            return black(o);
        }
        case Sign::Circle: disc(); return black({round_shape(x, y, 12.4 * u), round_shape(x, y, 8.75 * u, true)});
        case Sign::Square: {
            disc();
            double a = 10.84 * u, b = 7.3 * u;
            return black({{{x - a, y - a}, {x + a, y - a}, {x + a, y + a}, {x - a, y + a}}, {{x - b, y - b}, {x - b, y + b}, {x + b, y + b}, {x + b, y - b}}});
        }
        case Sign::Triangle: {
            disc();
            // Remonté d'un rien : son centre de gravité est plus bas que le milieu de sa hauteur.
            double a = 13.1 * u, top = y - 13.2 * u, low = y + 9.4 * u, in = 3.75 * u;
            double slope = std::hypot(a, low - top) / a, cut = in * slope;  // recul de la pointe, puis des coins
            double small = a * ((low - in) - (top + cut)) / (low - top);
            return black({{{x, top}, {x + a, low}, {x - a, low}}, {{x, top + cut}, {x - small, low - in}, {x + small, low - in}}});
        }
        case Sign::UpDown:
        case Sign::LeftRight: {
            // Les quatre flèches de la croix : en blanc celles dont on parle, en gris les deux autres.
            constexpr double far = 18.15, near = 2.9, half = 6.3, tip = 6.6;
            for (int pass = 0; pass < 2; ++pass)
                for (int i = 0; i < 4; ++i) {
                    bool lit = (i % 2 == 0) == (m.sign == Sign::UpDown);
                    if (lit != (pass == 1)) continue;
                    static const int turn[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
                    double dx = turn[i][0], dy = turn[i][1];
                    auto p = [&](double along, double aside) { return Point{x + (dx * along - dy * aside) * u, y + (dy * along + dx * aside) * u}; };
                    s.shape({{p(near, 0), p(near + tip, half), p(far, half), p(far, -half), p(near + tip, -half)}});
                    s.around(kBlack, kRing * u);
                    s.fill(lit ? kWhite : kGrey);
                }
            return;
        }
        case Sign::L1: case Sign::R1: case Sign::LB: case Sign::RB: {
            cap(kDisc, 13, 2.6, 10.5);
            centred(m.sign == Sign::L1 ? u"L1" : m.sign == Sign::R1 ? u"R1" : m.sign == Sign::LB ? u"LB" : u"RB", x, y - .8 * u, 14.4, u, o);
            return black(o);
        }
        case Sign::A: case Sign::B: case Sign::X: case Sign::Y: {
            disc();
            centred(std::u16string(1, u"ABXY"[int(m.sign) - int(Sign::A)]), x, y, 18.5, u, o);
            return black(o);
        }
        case Sign::Key:
            cap(key_half(m) - kRing, kDisc, 6.4, 6.4);
            centred(m.label, x, y, 14, u, o);
            return black(o);
        case Sign::KeyUp: case Sign::KeyDown: case Sign::KeyLeft: case Sign::KeyRight: {
            cap(kDisc, kDisc, 6.4, 6.4);
            bool flat = m.sign == Sign::KeyLeft || m.sign == Sign::KeyRight;
            double way = m.sign == Sign::KeyUp || m.sign == Sign::KeyLeft ? -1 : 1;
            auto p = [&](double along, double aside) { return flat ? Point{x + way * along * u, y + aside * u} : Point{x + aside * u, y + way * along * u}; };
            std::vector<Point> arrow = {p(9, 0), p(-.5, 8), p(-.5, 2.6), p(-9, 2.6), p(-9, -2.6), p(-.5, -2.6), p(-.5, -8)};
            return black({arrow});
        }
    }
}

double marks_width(const HelpLine& line) {  // du centre du dernier au bord gauche du premier
    double w = 0;
    for (size_t i = 0; i < line.marks.size(); ++i) w += i + 1 == line.marks.size() ? half_of(line.marks[i]) : 2 * half_of(line.marks[i]) + 5.5;
    return w;
}

}  // namespace

Anchor usual_anchor(int width, int height) {
    double u = height / 1440.;
    Anchor a;
    a.unit = u, a.x = width - 71.4 * u, a.y = 1383.05 * u, a.pitch = 69.47 * u, a.reach = 160 * u;
    return a;
}

std::vector<Strip> draw_help(const std::vector<HelpLine>& lines, const Anchor& at, int width, int height) {
    std::vector<Strip> out;
    double u = at.unit;
    int count = std::max(int(lines.size()), at.lines), right = std::min(width, int(std::ceil(at.x + (kFull + 2) * u)));
    for (int i = 0; i < count; ++i) {  // de bas en haut
        const HelpLine* line = i < int(lines.size()) ? &lines[lines.size() - 1 - size_t(i)] : nullptr;
        double y = at.y - i * at.pitch;
        // Toutes les touches s'alignent à droite, sur le bord des ronds.
        double shift = line && !line->marks.empty() ? (half_of(line->marks.back()) - kFull) : 0;
        double marks = line ? marks_width(*line) + shift : 0, text = line ? text_shape(line->text, 0, 0, kCapitalSize, kWide, kBetween, nullptr) : 0;
        double text_right = at.x - (marks - kFull + kTextRight) * u;
        double wide = line ? at.x - text_right + (text + kEdge + 3) * u : 0;
        if (i < at.lines) wide = std::max(wide, at.reach + 4 * u);
        Strip s;
        s.x = std::max(0, int(std::floor(at.x - wide)));
        s.y = std::max(0, int(std::floor(y - at.pitch / 2)));
        s.width = right - s.x;
        s.height = std::min(height, int(std::floor(y + at.pitch / 2))) - s.y;
        if (s.width <= 0 || s.height <= 0) continue;
        Sheet sheet(s.width, s.height);
        if (line) {
            double cy = y - s.y, x = at.x - s.x - shift * u;
            for (size_t n = line->marks.size(); n-- > 0;) {
                draw_mark(sheet, line->marks[n], x, cy, u);
                if (n) x -= (half_of(line->marks[n]) + 5.5 + half_of(line->marks[n - 1])) * u;
            }
            Outline o;
            text_shape(line->text, text_right - s.x - text * u, cy + (kCapitalSize / 2 + .2) * u, kCapitalSize * u, kWide, kBetween * u, &o);
            sheet.shape(o);
            sheet.around(kBlack, kEdge * u);
            sheet.fill(kWhite);
        }
        sheet.reduce(s.pixels);
        out.push_back(std::move(s));
    }
    return out;
}

// ---- retrouver les indications du jeu --------------------------------------------------------------------

Found find_hints(const uint8_t* pixels, size_t pitch, int left, int top, int width, int height, int plane_width, int plane_height) {
    Found found;
    if (width <= 0 || height <= 0) return found;
    auto alpha = [&](int x, int y) { return pixels[size_t(y) * pitch + size_t(x) * 4 + 3]; };
    // Chaque tache d'un seul tenant : ses bords et sa surface.
    struct Blot {
        int l, t, r, b, area;
        double cx = 0, cy = 0, size = 0;
        double x() const { return cx; }
        double y() const { return cy; }
    };
    std::vector<uint8_t> done(size_t(width) * height);
    std::vector<int> todo;
    std::vector<Blot> icons;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            size_t i = size_t(y) * width + x;
            if (done[i] || alpha(x, y) < 128) continue;
            Blot blot{x, y, x + 1, y + 1, 0};
            done[i] = 1;
            todo.assign(1, int(i));
            while (!todo.empty()) {
                int at = todo.back(), ax = at % width, ay = at / width;
                todo.pop_back();
                ++blot.area;
                blot.l = std::min(blot.l, ax), blot.r = std::max(blot.r, ax + 1), blot.t = std::min(blot.t, ay), blot.b = std::max(blot.b, ay + 1);
                const int next[4][2] = {{ax - 1, ay}, {ax + 1, ay}, {ax, ay - 1}, {ax, ay + 1}};
                for (auto& n : next) {
                    if (n[0] < 0 || n[1] < 0 || n[0] >= width || n[1] >= height) continue;
                    size_t j = size_t(n[1]) * width + n[0];
                    if (!done[j] && alpha(n[0], n[1]) >= 128) done[j] = 1, todo.push_back(int(j));
                }
            }
            // Un pictogramme : presque carré, plein, d'une taille raisonnable.
            int w = blot.r - blot.l, h = blot.b - blot.t;
            double size = double(std::max(w, h)) / plane_height, full = double(blot.area) / (double(w) * h);
            if (std::abs(w - h) > std::max(2, w / 14) || size <= .016 || size >= .05 || full <= .74) continue;
            // Son centre et sa taille au dixième de pixel, d'après ce que ses bords couvrent.
            double all = 0, wide = 0, tall = 0;
            for (int j = std::max(0, blot.t - 1); j < std::min(height, blot.b + 1); ++j)
                for (int i = std::max(0, blot.l - 1); i < std::min(width, blot.r + 1); ++i) {
                    double a = alpha(i, j) / 255.;
                    all += a, blot.cx += a * (i + .5), blot.cy += a * (j + .5);
                }
            for (int i = std::max(0, blot.l - 1); i < std::min(width, blot.r + 1); ++i) wide += alpha(i, int(blot.cy / all)) / 255.;
            for (int j = std::max(0, blot.t - 1); j < std::min(height, blot.b + 1); ++j) tall += alpha(int(blot.cx / all), j) / 255.;
            blot.cx /= all, blot.cy /= all, blot.size = (wide + tall) / 2;
            icons.push_back(blot);
        }
    // La colonne la plus à droite, d'au moins deux pictogrammes de même taille.
    std::vector<Blot> best;
    for (const Blot& a : icons) {
        std::vector<Blot> column;
        for (const Blot& b : icons)
            if (std::fabs(a.x() - b.x()) <= 2 && std::fabs(a.size - b.size) <= 3) column.push_back(b);
        if (column.size() >= 2 && (best.empty() || column[0].x() > best[0].x() + 2 || (std::fabs(column[0].x() - best[0].x()) <= 2 && column.size() > best.size()))) best = column;
    }
    if (best.size() < 2) return found;
    std::sort(best.begin(), best.end(), [](const Blot& a, const Blot& b) { return a.y() < b.y(); });
    double step = (best.back().y() - best.front().y()) / double(best.size() - 1), size = best[0].size;
    for (size_t i = 1; i < best.size(); ++i)
        if (std::fabs(best[i].y() - best[i - 1].y() - step) > size * .12) return found;
    if (step < size * 1.2 || step > size * 3) return found;
    Anchor& a = found.anchor;
    a.x = left + best.back().x(), a.y = top + best.back().y(), a.pitch = step, a.unit = size / (2 * kFull), a.lines = int(best.size());
    if (a.x < plane_width * .7 || a.y < plane_height * .6) return found;
    // Jusqu'où vont les mots : on part de l'icône vers la gauche, jusqu'à un grand vide.
    for (const Blot& b : best) {
        int empty = 0, x = b.l - 1, last = b.l;
        for (; x >= 0 && empty < size * 1.4; --x) {
            bool ink = false;
            for (int y = std::max(0, int(b.y() - size * .6)); !ink && y < std::min(height, int(b.y() + size * .6)); ++y) ink = alpha(x, y) > 8;
            if (ink) last = x, empty = 0;
            else ++empty;
        }
        a.reach = std::max(a.reach, best.back().x() - last);
    }
    // Les symboles de PlayStation sont les mêmes quand on les tourne d'un quart de tour ; A et B, non. Une touche de clavier est carrée.
    double full = 0;
    size_t letters = 0;
    for (const Blot& b : best) {
        full += double(b.area) / (double(b.r - b.l) * (b.b - b.t)) / double(best.size());
        double cx = b.x() - .5, cy = b.y() - .5, reach = size * .33, sum = 0;
        int n = 0;
        auto light = [&](double x, double y) { return double(pixels[size_t(std::lround(y)) * pitch + size_t(std::lround(x)) * 4]); };
        for (double v = -reach; v <= reach; v += size / 24)
            for (double h = -reach; h <= reach; h += size / 24, ++n) sum += std::fabs(light(cx + h, cy + v) - light(cx - v, cy + h));
        letters += sum / n > 34;
    }
    // (Le triangle non plus, mais il est seul de son espèce : des lettres, il y en a au moins deux.)
    found.pictures = full > .88 ? Pictures::Keys : letters >= 2 ? Pictures::Xbox : Pictures::PlayStation;
    found.good = true;
    return found;
}
