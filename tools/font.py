# Écrit src/font.hpp : le contour des lettres dont l'aide a besoin, pris dans DINish Condensed ExtraBold (licence libre OFL, src/DINish-OFL.txt).
import sys
from fontTools.ttLib import TTFont
from fontTools.pens.basePen import BasePen
font = TTFont(sys.argv[1]); cmap = font.getBestCmap(); glyphs = font.getGlyphSet(); hmtx = font['hmtx']
TEXT = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789ÀÂÇÈÉÊËÎÏÔÙÛÜŒ'’-+/.,:!?&() "
class Pen(BasePen):
    def __init__(s, g): super().__init__(g); s.out = []
    def _moveTo(s, p): s.out += [('M', p)]
    def _lineTo(s, p): s.out += [('L', p)]
    def _qCurveToOne(s, c, p): s.out += [('Q', c, p)]
    def _curveToOne(s, a, b, p): raise SystemExit('courbe cubique')
    def _closePath(s): pass
data, table = [], []
for ch in sorted(set(TEXT)):
    if ord(ch) not in cmap: raise SystemExit('manque ' + ch)
    name = cmap[ord(ch)]; pen = Pen(glyphs); glyphs[name].draw(pen); start = len(data)
    for op, *pts in pen.out:
        data.append({'M': 0, 'L': 1, 'Q': 2}[op])
        for x, y in pts: data += [round(x), round(y)]
    table.append((ord(ch), hmtx[name][0], start, len(data) - start))
pen = Pen(glyphs); glyphs[cmap[ord('H')]].draw(pen); cap = max(p[1] for _, *pts in pen.out for p in pts)
with open(sys.argv[2], 'w', encoding='utf8') as f:
    f.write('// Écrit par tools/font.py, à ne pas modifier : contours de DINish Condensed ExtraBold (licence OFL, voir DINish-OFL.txt).\n#pragma once\n#include <cstdint>\n\n')
    f.write('struct Letter { uint16_t code; int16_t advance; uint16_t from, count; };\nconstexpr int kCapital = %d;  // hauteur d\'une capitale\n' % cap)
    f.write('// 0 : départ x y ; 1 : droite x y ; 2 : courbe par x y jusqu\'à x y\n')
    f.write('constexpr int16_t kStrokes[] = {'); line = ''
    for i, v in enumerate(data):
        line += '%d,' % v
        if len(line) > 150: f.write('\n    ' + line); line = ''
    f.write('\n    ' + line + '\n};\nconstexpr Letter kLetters[] = {')
    for i, t in enumerate(table): f.write(('\n    ' if i % 8 == 0 else ' ') + '{%d, %d, %d, %d},' % t)
    f.write('\n};\n')
print(len(table), 'lettres,', len(data) * 2, 'octets, capitale', cap, 'sur', font['head'].unitsPerEm)
