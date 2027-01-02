#!/usr/bin/env python3
"""As figuras das Configurações e do Tutorial (PaperCraft/arte/*.svg): peças de cartolina com espessura, sem contorno preto.

    python3 PaperCraft/arte/fonte/desenhar.py

Cada peça é uma forma com quatro camadas: a sombra na mesa, a parede (a cor mais escura, deslocada como na interface: 0,3 para a
direita e 0,85 para baixo), a face e um fio claro na quina de cima. Os desenhos são originais do FlipPad; os .svg gerados podem
ser editados à mão. O leitor de SVG do aplicativo (src/brand/SvgArt) não usa gradientes nem textos: aqui só há caminhos.
"""
import math, os

OUT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CREAM, KRAFT, BLUE, SKY, ORANGE, RED, GREEN, PINK, LILAC, YELLOW, WOOD, INK = (
    "#FBF4E4", "#CFA063", "#4A86C5", "#A9CDF0", "#F0A23C", "#D9604A", "#7DB26B", "#EFA6B8", "#B9A3E3", "#F2C64B", "#C8A378", "#3E342A")


def shade(c, k):
    r, g, b = (int(c[i:i + 2], 16) for i in (1, 3, 5))
    f = (lambda v: v * k) if k <= 1 else (lambda v: v + (255 - v) * (k - 1))
    return "#%02X%02X%02X" % tuple(max(0, min(255, round(f(v)))) for v in (r, g, b))


def num(v): return ("%.1f" % v).rstrip("0").rstrip(".")


class Art:
    def __init__(self): self.rows = []

    def raw(self, d, fill="none", stroke=None, width=0, opacity=1.0):
        s = f'  <path d="{d}" fill="{fill}"'
        if stroke: s += f' stroke="{stroke}" stroke-width="{num(width)}" stroke-linecap="round" stroke-linejoin="round"'
        if opacity < 1: s += f' opacity="{num(opacity)}"' if opacity >= .1 else f' opacity="{opacity:.2f}"'
        self.rows.append(s + "/>")

    # `shape(dx, dy)` devolve o caminho deslocado
    def piece(self, shape, color, depth=6, shadow=True, light=True):
        if shadow: self.raw(shape(depth * .9 + 2, depth * 1.5 + 2.5), "#3A220A", opacity=.16)
        wall = shade(color, .68)
        n = max(1, int(round(depth)))
        for i in range(n, 0, -1): self.raw(shape(i * .30 * depth / n, i * .85 * depth / n), wall)
        self.raw(shape(0, 0), color)
        if light: self.raw(shape(0, 0), "none", shade(color, 1.45), 1.6, .75)

    def save(self, name, note):
        path = os.path.join(OUT, name + ".svg")
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write('<?xml version="1.0" encoding="UTF-8"?>\n<!-- FlipPad: %s. Gerado por PaperCraft/arte/fonte/desenhar.py. -->\n'
                    '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 128 128" width="128" height="128">\n%s\n</svg>\n' % (note, "\n".join(self.rows)))


def poly(points, close=True):
    def shape(dx, dy): return "M" + "L".join(f"{num(x + dx)} {num(y + dy)}" for x, y in points) + ("Z" if close else "")
    return shape


def rrect(x, y, w, h, r, turn=0):
    r = min(r, w / 2, h / 2); k = r * .4477
    cx, cy, a = x + w / 2, y + h / 2, math.radians(turn)
    def p(px, py, dx, dy):
        qx, qy = px - cx, py - cy
        return f"{num(cx + qx * math.cos(a) - qy * math.sin(a) + dx)} {num(cy + qx * math.sin(a) + qy * math.cos(a) + dy)}"
    def shape(dx, dy):
        P = lambda px, py: p(px, py, dx, dy)
        return (f"M{P(x + r, y)}L{P(x + w - r, y)}C{P(x + w - k, y)} {P(x + w, y + k)} {P(x + w, y + r)}L{P(x + w, y + h - r)}"
                f"C{P(x + w, y + h - k)} {P(x + w - k, y + h)} {P(x + w - r, y + h)}L{P(x + r, y + h)}C{P(x + k, y + h)} {P(x, y + h - k)} {P(x, y + h - r)}"
                f"L{P(x, y + r)}C{P(x, y + k)} {P(x + k, y)} {P(x + r, y)}Z")
    return shape


def oval(cx, cy, rx, ry=None):
    ry = rx if ry is None else ry
    return rrect(cx - rx, cy - ry, 2 * rx, 2 * ry, 1e9) if rx == ry else _ellipse(cx, cy, rx, ry)


def _ellipse(cx, cy, rx, ry):
    k = .5523
    def shape(dx, dy):
        x, y = cx + dx, cy + dy
        n = num
        return (f"M{n(x - rx)} {n(y)}C{n(x - rx)} {n(y - ry * k)} {n(x - rx * k)} {n(y - ry)} {n(x)} {n(y - ry)}C{n(x + rx * k)} {n(y - ry)} {n(x + rx)} {n(y - ry * k)} {n(x + rx)} {n(y)}"
                f"C{n(x + rx)} {n(y + ry * k)} {n(x + rx * k)} {n(y + ry)} {n(x)} {n(y + ry)}C{n(x - rx * k)} {n(y + ry)} {n(x - rx)} {n(y + ry * k)} {n(x - rx)} {n(y)}Z")
    return shape


def star(cx, cy, r, turn=-90, inner=.47, n=5):
    return poly([(cx + (r if i % 2 == 0 else r * inner) * math.cos(math.radians(turn + i * 180 / n)),
                  cy + (r if i % 2 == 0 else r * inner) * math.sin(math.radians(turn + i * 180 / n))) for i in range(2 * n)])


def path(template):
    """Um caminho escrito com {x,y}: os pares entre chaves recebem o deslocamento."""
    import re
    def shape(dx, dy): return re.sub(r"\{([-\d.]+),([-\d.]+)\}", lambda m: f"{num(float(m[1]) + dx)} {num(float(m[2]) + dy)}", template)
    return shape


def idioma():
    a = Art()
    a.piece(path("M{16,18}L{74,18}C{81,18} {84,22} {84,28}L{84,58}C{84,65} {80,68} {74,68}L{44,68}L{28,82}L{31,68}L{16,68}C{10,68} {7,64} {7,58}L{7,28}C{7,22} {10,18} {16,18}Z"), BLUE)
    a.raw("M31 58L45 28L59 58M36 48L54 48", "none", CREAM, 6.5)
    a.piece(path("M{58,50}L{110,50}C{117,50} {120,54} {120,60}L{120,92}C{120,99} {116,102} {110,102}L{103,102}L{107,116}L{90,102}L{58,102}C{51,102} {48,98} {48,92}L{48,60}C{48,54} {51,50} {58,50}Z"), ORANGE)
    a.raw("M84 58L84 65M66 66L102 66M95 67C91 80 80 90 67 94M73 68C78 80 88 90 101 94", "none", INK, 5)
    a.save("idioma", "Configurações, Idioma")


def audio():
    a = Art()
    a.piece(rrect(76, 6, 13, 62, 4, 33), WOOD, 5)            # o braço
    a.piece(rrect(95, 2, 18, 20, 5, 33), shade(KRAFT, .8), 5)  # a mão
    a.piece(path("M{70,52}C{80,60} {80,70} {74,77}C{72,82} {77,88} {74,97}C{68,113} {42,122} {26,110}C{8,97} {12,70} {29,62}C{38,58} {43,62} {49,59}C{55,50} {62,46} {70,52}Z"), KRAFT, 7)
    a.raw(oval(50, 82, 12)(0, 0), shade(KRAFT, .35))
    a.raw(oval(50, 82, 15)(0, 0), "none", CREAM, 2.6)
    a.raw(rrect(26, 92, 24, 6, 2, 33)(0, 0), shade(KRAFT, .45))
    a.raw("M35 97L98 14M40 100L103 17", "none", "#FFF8E8", 1.6, .9)
    a.piece(path("M{96,66}L{118,60}L{118,92}C{118,98} {112,102} {107,101}C{101,100} {101,92} {106,89}C{109,87} {111,87} {113,88}L{113,72}L{101,75}L{101,98}C{101,104} {95,108} {90,107}C{84,106} {84,98} {89,95}C{92,93} {94,93} {96,94}Z"), RED, 4)
    a.save("audio", "Configurações, Áudio")


def acesso():
    a = Art()
    a.piece(oval(63, 61, 53), GREEN, 8)
    a.raw(oval(63, 61, 44)(0, 0), "none", shade(GREEN, 1.5), 3, .8)
    a.piece(oval(63, 31, 9.5), CREAM, 4)
    a.piece(path("M{31,45}C{34,42} {38,43} {42,44}C{55,48} {71,48} {84,44}C{88,43} {92,42} {95,45}C{98,49} {95,53} {90,54}L{75,58}L{75,68}L{84,93}C{86,98} {83,102} {79,102}C{75,103} {72,101} {71,97}L{63,76}L{55,97}C{54,101} {51,103} {47,102}C{43,102} {40,98} {42,93}L{51,68}L{51,58}L{36,54}C{31,53} {28,49} {31,45}Z"), CREAM, 5)
    a.save("acesso", "Configurações, Acessibilidade")


def geral():
    a = Art()
    a.piece(rrect(8, 12, 108, 98, 14), KRAFT, 8)
    for y, x, c in ((36, 78, BLUE), (61, 40, ORANGE), (86, 88, GREEN)):
        a.raw(rrect(21, y - 4.5, 82, 9, 4.5)(0, 0), shade(KRAFT, .55))
        a.raw(rrect(21, y - 4.5, x - 21, 9, 4.5)(0, 0), shade(c, 1.15))
        a.piece(rrect(x - 11, y - 11, 22, 22, 7), CREAM, 5)
        a.raw(oval(x, y, 4.2)(0, 0), c)
    a.save("geral", "Configurações, Preferências gerais")


def tutorial():
    a = Art()
    a.piece(path("M{10,24}L{62,24}L{114,24}L{114,102}L{62,102}L{10,102}Z"), BLUE, 8)
    a.piece(path("M{16,18}C{34,12} {52,14} {62,22}L{62,94}C{52,87} {34,86} {16,91}Z"), CREAM, 3, False)
    a.piece(path("M{108,18}C{90,12} {72,14} {62,22}L{62,94}C{72,87} {90,86} {108,91}Z"), shade(CREAM, .97), 3, False)
    for y in (32, 44, 56, 68): a.raw(f"M24 {y + 1}C34 {y - 3} 45 {y - 2} 54 {y + 3}", "none", SKY, 3.4)
    a.piece(star(86, 50, 19), YELLOW, 5)
    a.piece(path("M{70,14}L{82,12}L{82,40}L{76,34}L{70,42}Z"), RED, 3, False)
    a.save("tutorial", "Configurações, Tutorial")


def passos():
    a = Art()
    a.piece(rrect(20, 14, 78, 96, 9, -6), "#4A4138", 8)
    a.piece(rrect(27, 18, 72, 88, 5, -6), CREAM, 3, False)
    for i in range(6): a.raw(f"M{33 + i * 11.2:.1f} {15.5 - i * 1.18:.1f}L{33.9 + i * 11.2:.1f} {25 - i * 1.18:.1f}", "none", "#8A7C6B", 4)
    a.piece(star(64, 64, 24, -96), YELLOW, 6)
    a.piece(path("M{84,84}L{118,97}L{103,102}L{97,117}Z"), RED, 4)
    a.save("passos", "Tutorial, Primeiros passos")


def editor():
    a = Art()
    a.piece(rrect(7, 14, 112, 72, 9), WOOD, 8)
    a.raw(rrect(16, 23, 94, 54, 3)(0, 0), "#F7FCFF")
    for x in (34, 53, 72, 91): a.raw(f"M{x} 24L{x} 76", "none", SKY, 1.3, .8)
    for y in (36, 50, 64): a.raw(f"M17 {y}L109 {y}", "none", SKY, 1.3, .8)
    a.piece(path("M{34,68}C{38,42} {52,34} {63,46}C{72,56} {84,52} {92,34}C{94,54} {80,68} {64,66}C{54,64} {46,60} {34,68}Z"), ORANGE, 3)
    a.piece(rrect(12, 94, 104, 22, 6), CREAM, 5)
    for i, c in enumerate((SKY, YELLOW, PINK, GREEN, SKY)): a.raw(rrect(18 + i * 19, 98.5, 15, 13, 2.5)(0, 0), c)
    a.save("editor", "Tutorial, Conhecendo o editor")


def desenho():
    a = Art()
    a.piece(rrect(8, 26, 92, 84, 6, -4), CREAM, 5)
    a.raw("M22 88C30 60 42 58 48 72C54 86 64 84 72 66", "none", BLUE, 8)
    a.raw("M26 98C46 92 68 94 86 88", "none", PINK, 6)
    a.piece(poly([(60, 72), (66, 55), (106, 12), (119, 24), (78, 67)]), YELLOW, 6)
    a.raw("M60 72L66 55L78 67Z", "#EBCB9A")
    a.raw("M60 72L62.6 64.6L67.8 69.4Z", INK)
    a.raw("M97 21.5L110 33.5", "none", shade(YELLOW, .6), 3)
    a.piece(poly([(106, 12), (112, 5), (125, 17), (119, 24)]), PINK, 5, False)
    a.save("desenho", "Tutorial, Desenho e brushes")


def animacao():
    a = Art()
    for i, (x, y, c) in enumerate(((34, 10, shade(CREAM, .9)), (21, 20, shade(CREAM, .95)), (8, 30, CREAM))): a.piece(rrect(x, y, 84, 72, 6), c, 5, i == 2)
    a.raw("M18 88C26 40 40 40 47 80C53 52 64 52 70 80C74 64 79 64 84 74", "none", SKY, 3.2)
    for x, y, o in ((22, 78, .35), (33, 53, .55), (47, 79, .75)): a.raw(oval(x, y, 7)(0, 0), ORANGE, opacity=o)
    a.piece(oval(59, 60, 8.5), ORANGE, 4)
    a.piece(oval(100, 100, 19), BLUE, 6)
    a.raw("M94.5 90L110.5 100L94.5 110Z", CREAM)
    a.save("animacao", "Tutorial, Animação")


def midia():
    a = Art()
    a.piece(rrect(8, 22, 78, 78, 7, -5), "#4A4138", 6)
    for i in range(5):
        for x in (15, 74): a.raw(rrect(x - i * .3 + (1.2 if x < 50 else -1.2), 30 + i * 13.2, 7.5, 7.5, 1.5, -5)(0, 0), CREAM)
    a.raw(rrect(28, 34, 38, 25, 2, -5)(0, 0), SKY); a.raw("M29 58L41 45L49 52L56 43L66 54.5L65.8 56Z", GREEN); a.raw(rrect(28, 65, 38, 25, 2, -5)(0, 0), PINK)
    a.raw(oval(47, 77, 7)(0, 0), CREAM)
    a.piece(path("M{84,30}L{118,20}L{118,80}C{118,91} {108,98} {99,96}C{88,94} {88,80} {97,75}C{102,72} {106,72} {110,74}L{110,42}L{92,47}L{92,96}C{92,107} {82,114} {73,112}C{62,110} {62,96} {71,91}C{76,88} {80,88} {84,90}Z"), ORANGE, 6)
    a.save("midia", "Tutorial, Áudio e mídia")


def avancado():
    a = Art()
    a.piece(rrect(8, 34, 84, 76, 8), LILAC, 6)
    a.raw(rrect(18, 44, 64, 56, 4)(0, 0), CREAM)
    a.raw("M26 88C36 60 46 60 52 76C58 90 66 88 74 68", "none", BLUE, 7)
    a.raw("M29 92C39 64 49 64 55 80C61 94 69 92 77 72", "none", PINK, 3, .9)
    a.piece(poly([(50, 80), (57, 87), (104, 40), (97, 33)]), "#4A4138", 5)
    a.raw("M94 36L101 43", "none", CREAM, 5)
    a.piece(star(102, 24, 19, -80), YELLOW, 5)
    for x, y, r, c in ((72, 18, 6, PINK), (118, 58, 6, ORANGE), (84, 6, 4, BLUE)): a.raw(star(x, y, r, -90, .4, 4)(0, 0), c)
    a.save("avancado", "Tutorial, Recursos avançados")


def exercicio():
    a = Art()
    a.piece(rrect(10, 14, 96, 66, 9), CREAM, 7)
    a.piece(rrect(24, 30, 42, 32, 8), BLUE, 5)
    a.raw("M39 38L54 46L39 54Z", CREAM)
    a.raw(rrect(74, 32, 22, 6, 3)(0, 0), SKY); a.raw(rrect(74, 45, 22, 6, 3)(0, 0), SKY)
    a.piece(path("M{58,54}C{62,50} {68,51} {70,56}L{76,72}L{94,72}C{106,72} {113,79} {113,90}C{113,106} {104,117} {88,117}C{76,117} {70,112} {64,102}L{52,87}C{49,82} {54,76} {60,79}L{65,82}L{57,62}C{56,59} {56,56} {58,54}Z"), "#F3CBA2", 6)
    a.raw("M84 73L84 84M93 74L93 84M102 76L102 85", "none", shade("#F3CBA2", .75), 2.6)
    a.save("exercicio", "Tutorial, tutoriais interativos")


for f in (idioma, audio, acesso, geral, tutorial, passos, editor, desenho, animacao, midia, avancado, exercicio): f()
print("ok")
