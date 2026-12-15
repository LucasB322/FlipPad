#!/usr/bin/env python3
"""Desenha a identidade visual do FlipPad 3D (logo, ícones e ilustrações das ferramentas) em SVG.

Os SVGs em branding/ são a FONTE ÚNICA da marca: o aplicativo lê esses arquivos para desenhar a logo na interface e nas
telas de abertura, e a ferramenta flippad_brand gera a partir deles os ícones de Windows, Linux, Android e iOS.

Este script é só o "lápis" que produziu esses SVGs: formas simples + um leve tremor determinístico (cada traço parece
feito à mão, mas sai igual toda vez). Para mudar a marca:
  - ajuste aqui (cores, proporções, letras) e rode:  python3 branding/fonte/desenhar.py
  - ou edite os SVGs direto num editor vetorial (Inkscape etc.), convertendo textos e objetos em caminhos.
Depois rode a ferramenta flippad_brand (ver branding/LEIAME.md) para regenerar os ícones das plataformas.
Só usa a biblioteca padrão do Python.
"""
import math
import os
import random

AQUI = os.path.dirname(os.path.abspath(__file__))
SAIDA = os.path.dirname(AQUI)

# ------------------------------------------------------------------ paleta da marca
TINTA = "#2A2F45"        # contorno (tinta azul-marinho)
LARANJA = "#FF9F1C"      # cor da marca (fundo do ícone)
LARANJA_ESCURO = "#E9820C"
PAPEL = "#FFF9EC"        # folha da frente
PAPEL_2 = "#F6E7C8"      # folhas de trás
PAPEL_3 = "#EAD3A6"
AZUL = "#3C8DFF"
AZUL_CLARO = "#BFDDFB"
MARGEM = "#F29C93"       # linha de margem do caderno
ESTRELA = "#FFD23F"
ESTRELA_SOMBRA = "#F5A623"
BOCHECHA = "#FF8FA3"
BRANCO = "#FFFFFF"


# ------------------------------------------------------------------ geometria
def lerp(a, b, t):
    return (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t)


def rotate(points, angle_deg, cx, cy):
    a = math.radians(angle_deg)
    ca, sa = math.cos(a), math.sin(a)
    return [(cx + (x - cx) * ca - (y - cy) * sa, cy + (x - cx) * sa + (y - cy) * ca) for x, y in points]


def translate(points, dx, dy):
    return [(x + dx, y + dy) for x, y in points]


def scale(points, s, cx=0.0, cy=0.0):
    return [(cx + (x - cx) * s, cy + (y - cy) * s) for x, y in points]


def length(points, closed):
    pts = points + [points[0]] if closed else points
    return sum(math.dist(pts[k], pts[k + 1]) for k in range(len(pts) - 1))


def resample(points, closed, step):
    pts = points + [points[0]] if closed else list(points)
    acc = [0.0]
    for k in range(1, len(pts)):
        acc.append(acc[-1] + math.dist(pts[k - 1], pts[k]))
    total = acc[-1]
    if total < 1e-6:
        return [points[0]]
    n = max(6 if closed else 2, int(math.ceil(total / step)))
    out = []
    seg = 1
    count = n if closed else n + 1
    for k in range(count):
        s = total * k / n
        while seg < len(acc) - 1 and acc[seg] < s:
            seg += 1
        seg_len = acc[seg] - acc[seg - 1]
        f = (s - acc[seg - 1]) / seg_len if seg_len > 1e-9 else 0.0
        out.append(lerp(pts[seg - 1], pts[seg], f))
    return out


def wobble(points, closed, amp, seed, step=10.0):
    """Tremor de mão: desloca os pontos na direção normal com um ruído suave (periódico nos contornos fechados)."""
    if amp <= 0 or len(points) < 2:
        return points
    pts = resample(points, closed, step)
    n = len(pts)
    rnd = random.Random(seed)
    total = length(points, closed)
    k1 = max(1, round(total / 140.0))
    k2 = 2 * k1 + 1
    p1, p2 = rnd.uniform(0, 2 * math.pi), rnd.uniform(0, 2 * math.pi)
    out = []
    for k in range(n):
        u = k / (n if closed else max(1, n - 1))
        prev = pts[(k - 1) % n] if closed else pts[max(0, k - 1)]
        nxt = pts[(k + 1) % n] if closed else pts[min(n - 1, k + 1)]
        tx, ty = nxt[0] - prev[0], nxt[1] - prev[1]
        tl = math.hypot(tx, ty) or 1.0
        nx, ny = -ty / tl, tx / tl
        w = amp * (0.65 * math.sin(2 * math.pi * k1 * u + p1) + 0.35 * math.sin(2 * math.pi * k2 * u + p2))
        if not closed:  # as pontas tremem menos (a mão começa e termina com mais precisão)
            w *= 0.55 + 0.45 * math.sin(math.pi * u)
        out.append((pts[k][0] + nx * w, pts[k][1] + ny * w))
    return out


def fmt(v):
    s = f"{v:.1f}"
    return s[:-2] if s.endswith(".0") else s


def smooth_path(points, closed):
    """Catmull-Rom -> curvas cúbicas."""
    n = len(points)
    if n == 1:
        x, y = points[0]
        return f"M{fmt(x)} {fmt(y)}h0.01"
    if n == 2:
        (x0, y0), (x1, y1) = points
        return f"M{fmt(x0)} {fmt(y0)}L{fmt(x1)} {fmt(y1)}"

    def at(k):
        return points[k % n] if closed else points[min(max(k, 0), n - 1)]

    d = f"M{fmt(points[0][0])} {fmt(points[0][1])}"
    for k in range(n if closed else n - 1):
        p0, p1, p2, p3 = at(k - 1), at(k), at(k + 1), at(k + 2)
        c1 = (p1[0] + (p2[0] - p0[0]) / 6, p1[1] + (p2[1] - p0[1]) / 6)
        c2 = (p2[0] - (p3[0] - p1[0]) / 6, p2[1] - (p3[1] - p1[1]) / 6)
        d += f"C{fmt(c1[0])} {fmt(c1[1])} {fmt(c2[0])} {fmt(c2[1])} {fmt(p2[0])} {fmt(p2[1])}"
    return d + ("Z" if closed else "")


def rounded_rect(x, y, w, h, r, per_corner=7):
    pts = []
    corners = [(x + w - r, y + r, -90), (x + w - r, y + h - r, 0), (x + r, y + h - r, 90), (x + r, y + r, 180)]
    for cx, cy, a0 in corners:
        for k in range(per_corner + 1):
            a = math.radians(a0 + 90 * k / per_corner)
            pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return pts


def ellipse(cx, cy, rx, ry, a0=0.0, a1=360.0, n=48):
    """Arco de elipse em graus, no sentido do SVG (y para baixo): 0 = direita, 90 = embaixo."""
    count = max(2, int(abs(a1 - a0) / 360.0 * n) + 1)
    return [(cx + rx * math.cos(math.radians(a0 + (a1 - a0) * k / (count - 1))),
             cy + ry * math.sin(math.radians(a0 + (a1 - a0) * k / (count - 1)))) for k in range(count)]


def star(cx, cy, outer, inner, rot=-90.0, points=5):
    pts = []
    for k in range(points * 2):
        r = outer if k % 2 == 0 else inner
        a = math.radians(rot + 180.0 * k / points)
        pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return pts


def bezier(p0, p1, p2, p3, n=24):
    out = []
    for k in range(n + 1):
        t = k / n
        mt = 1 - t
        out.append((mt ** 3 * p0[0] + 3 * mt * mt * t * p1[0] + 3 * mt * t * t * p2[0] + t ** 3 * p3[0],
                    mt ** 3 * p0[1] + 3 * mt * mt * t * p1[1] + 3 * mt * t * t * p2[1] + t ** 3 * p3[1]))
    return out


# ------------------------------------------------------------------ SVG
class Desenho:
    def __init__(self, largura, altura, seed):
        self.w, self.h = largura, altura
        self.elementos = []
        self.rnd = random.Random(seed)
        self.seed = seed

    def novo_seed(self):
        return self.rnd.randrange(1, 10 ** 6)

    def traco(self, points, closed=False, fill="none", stroke=TINTA, sw=10.0, grupo=None, amp=None, step=9.0,
              ident=None, opacity=None, join="round"):
        if amp is None:
            amp = sw * 0.18
        pts = wobble(points, closed, amp, self.novo_seed(), step) if amp > 0 else points
        d = smooth_path(pts, closed)
        attrs = [f'd="{d}"', f'fill="{fill}"']
        if stroke != "none" and sw > 0:
            attrs += [f'stroke="{stroke}"', f'stroke-width="{fmt(sw)}"', 'stroke-linecap="round"',
                      f'stroke-linejoin="{join}"']
        else:
            attrs.append('stroke="none"')
        if opacity is not None:
            attrs.append(f'opacity="{opacity}"')
        if grupo:
            attrs.append(f'class="{grupo}"')
        if ident:
            attrs.append(f'id="{ident}"')
        self.elementos.append("<path " + " ".join(attrs) + "/>")

    def ponto(self, x, y, sw, cor=TINTA, grupo=None):
        attrs = [f'd="M{fmt(x)} {fmt(y)}h0.01"', 'fill="none"', f'stroke="{cor}"', f'stroke-width="{fmt(sw)}"',
                 'stroke-linecap="round"']
        if grupo:
            attrs.append(f'class="{grupo}"')
        self.elementos.append("<path " + " ".join(attrs) + "/>")

    def salvar(self, nome, titulo, vb=None):
        vb = vb or (0, 0, self.w, self.h)
        caminho = os.path.join(SAIDA, nome)
        os.makedirs(os.path.dirname(caminho), exist_ok=True)
        with open(caminho, "w", encoding="utf-8") as f:
            f.write('<?xml version="1.0" encoding="UTF-8"?>\n')
            f.write(f'<!-- FlipPad 3D — {titulo}. Gerado por branding/fonte/desenhar.py (pode ser editado à mão). -->\n')
            f.write(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{" ".join(fmt(v) for v in vb)}" '
                    f'width="{fmt(vb[2])}" height="{fmt(vb[3])}">\n')
            for e in self.elementos:
                f.write("  " + e + "\n")
            f.write("</svg>\n")
        print("  " + nome)


# ------------------------------------------------------------------ o símbolo: bloco de animação + estrela
def simbolo(d, ox=0.0, oy=0.0, s=1.0, detalhes=True, grupos=True):
    """Bloco de folhas com espiral, canto virando (o flip), linhas de caderno e uma estrela que ganhou vida.
    Coordenadas de projeto numa caixa de 512; (ox, oy, s) posicionam o símbolo."""
    def T(points):
        return [(ox + x * s, oy + y * s) for x, y in points]

    def g(nome):
        return nome if grupos else None

    w = 1.0 * s
    ang = -3.0
    centro = (256, 262)
    folha = rounded_rect(126, 112, 262, 300, 16)
    # folhas de trás (a pilha do flipbook)
    for k, cor in ((2, PAPEL_3), (1, PAPEL_2)):
        tras = rotate(translate(folha, 9 * k, 10 * k), ang + 2.2 * k, *centro)
        d.traco(T(tras), True, fill=cor, sw=12 * w, grupo=g("paginas"))
    # folha da frente com o canto inferior direito dobrado (virando)
    a, b = (388, 346), (322, 412)
    frente = [(126, 128), (142, 112), (372, 112), (388, 128), a, b, (142, 412), (126, 396)]
    frente = rotate(frente, ang, *centro)
    d.traco(T(frente), True, fill=PAPEL, sw=14 * w, grupo=g("folha"))
    if detalhes:
        # linhas do caderno e a margem
        for k, y in enumerate((196, 240, 284, 328, 372)):
            x1 = 146 if y < 330 else 146
            x2 = 368 if y < 330 else (352 - (y - 330) * 0.95)
            d.traco(T(rotate([(x1, y), (x2, y)], ang, *centro)), stroke=AZUL_CLARO, sw=5 * w, grupo=g("linhas"),
                    amp=1.0 * w)
        d.traco(T(rotate([(160, 150), (160, 398)], ang, *centro)), stroke=MARGEM, sw=4.5 * w, grupo=g("linhas"),
                amp=1.0 * w)
    # a aba dobrada
    ax, ay = a
    bx, by = b
    cx, cy = 388.0, 412.0
    # reflexão do canto (cx, cy) sobre a reta AB = a ponta da dobra
    vx, vy = bx - ax, by - ay
    t = ((cx - ax) * vx + (cy - ay) * vy) / (vx * vx + vy * vy)
    px, py = ax + vx * t, ay + vy * t
    tip = (2 * px - cx, 2 * py - cy)
    aba = rotate([a, (tip[0] + 6, tip[1] + 4), b], ang, *centro)
    d.traco(T(aba), True, fill=PAPEL_2, sw=12 * w, grupo=g("folha"))
    # espiral
    if detalhes:
        for k, x in enumerate((168, 212, 256, 300, 344)):
            furo = rotate([(x, 132)], ang, *centro)[0]
            d.ponto(*T([furo])[0], 13 * w, grupo=g("espiral"))
            argola = ellipse(x + 3, 108, 11, 26, 160, 520, 40)
            d.traco(T(rotate(argola, ang, *centro)), sw=9 * w, grupo=g("espiral"), amp=0.8 * w)
    # movimento (a estrela vem pulando da esquerda)
    if detalhes:
        for (x1, y1, x2, y2) in ((150, 232, 98, 222), (146, 272, 80, 268), (152, 312, 104, 318)):
            d.traco(T([(x1, y1), (x2, y2)]), sw=11 * w, grupo=g("movimento"), amp=1.5 * w)
    # a estrela
    e = star(262, 272, 96, 46, -100)
    e = resample(e, True, 4.0)
    d.traco(T(e), True, fill=ESTRELA, sw=13 * w, grupo=g("estrela"), amp=2.0 * w, step=12)
    if detalhes:
        brilho = [(214, 236), (226, 226), (240, 222)]
        d.traco(T(brilho), stroke=BRANCO, sw=8 * w, grupo=g("estrela"), amp=0.5 * w)
        # rosto
        d.traco(T(ellipse(244, 262, 6.5, 9.5)), True, fill=TINTA, stroke="none", sw=0, grupo=g("rosto"), amp=0)
        d.traco(T(ellipse(280, 258, 6.5, 9.5)), True, fill=TINTA, stroke="none", sw=0, grupo=g("rosto"), amp=0)
        d.traco(T(ellipse(232, 284, 9, 5.5)), True, fill=BOCHECHA, stroke="none", sw=0, grupo=g("rosto"), amp=0,
                opacity="0.75")
        d.traco(T(ellipse(294, 280, 9, 5.5)), True, fill=BOCHECHA, stroke="none", sw=0, grupo=g("rosto"), amp=0,
                opacity="0.75")
        d.traco(T(bezier((246, 286), (254, 298), (270, 297), (278, 284), 12)), sw=6.5 * w, grupo=g("rosto"),
                amp=0.4 * w)


def simbolo_pequeno(d, ox=0.0, oy=0.0, s=1.0):
    """Versão para 16-32 px: só a folha e a estrela, com traços grossos."""
    def T(points):
        return [(ox + x * s, oy + y * s) for x, y in points]
    folha = rotate(rounded_rect(118, 104, 276, 316, 26), -3, 256, 262)
    d.traco(T(translate(folha, 16, 18)), True, fill=PAPEL_3, sw=26 * s, amp=0)
    d.traco(T(folha), True, fill=PAPEL, sw=28 * s, amp=0)
    e = resample(star(258, 270, 112, 56, -100), True, 6.0)
    d.traco(T(e), True, fill=ESTRELA, sw=26 * s, amp=0)


# ------------------------------------------------------------------ o nome, em letras feitas à mão
def arco(cx, cy, rx, ry, a0, a1, n=28):
    """Arco com y para CIMA (letras): 0° = direita, 90° = topo."""
    count = max(2, int(abs(a1 - a0) / 360.0 * n) + 2)
    return [(cx + rx * math.cos(math.radians(a0 + (a1 - a0) * k / (count - 1))),
             cy + ry * math.sin(math.radians(a0 + (a1 - a0) * k / (count - 1)))) for k in range(count)]


LETRAS = {
    # cada letra: (avanço, [traços]); y para cima a partir da linha de base; altura das maiúsculas = 100
    "F": (56, [[(0, 0), (0, 100)], [(0, 100), (26, 102), (50, 99)], [(0, 54), (38, 55)]]),
    "l": (26, [[(0, 108), (0, 16)] + arco(12, 14, 12, 14, 180, 300)[1:]]),
    "i": (20, [[(0, 64), (0, 0)], [(0, 90)]]),
    "p": (58, [[(0, 64), (0, -42)], arco(25, 32, 25, 32, 168, -168)]),
    "P": (60, [[(0, 0), (0, 100)], [(0, 100), (24, 100)] + arco(24, 74, 28, 26, 90, -90)[1:] + [(0, 48)]]),
    "a": (60, [arco(23, 32, 24, 32, 25, 385), [(47, 64), (47, 14)] + arco(57, 14, 10, 14, 180, 290)[1:]]),
    "d": (60, [arco(23, 32, 24, 32, 25, 385), [(47, 108), (47, 14)] + arco(57, 14, 10, 14, 180, 290)[1:]]),
    "3": (52, [arco(22, 77, 22, 23, 155, -90), arco(23, 28, 25, 28, 90, -155)]),
    "D": (64, [[(0, 0), (0, 100)], [(0, 100), (16, 100)] + arco(16, 50, 42, 50, 90, -90)[1:] + [(0, 0)]]),
}


def palavra(d, texto, x, base, altura, cor, sw, seed, grupo=None, espaco=14.0):
    """Escreve `texto` com as LETRAS acima. Cada letra ganha um leve giro e um pulinho na linha de base."""
    rnd = random.Random(seed)
    s = altura / 100.0
    for ch in texto:
        if ch == " ":
            x += 26 * s
            continue
        avanco, tracos = LETRAS[ch]
        giro = rnd.uniform(-3.5, 3.5)
        pulo = rnd.uniform(-3.0, 3.0) * s
        cx = x + avanco * s / 2
        for tr in tracos:
            pts = [(x + px * s, base - py * s - pulo) for px, py in tr]
            pts = rotate(pts, giro, cx, base - 50 * s)
            if len(tr) == 1:
                d.ponto(pts[0][0], pts[0][1], sw * 1.3, cor, grupo)
            else:
                d.traco(pts, sw=sw, stroke=cor, grupo=grupo, amp=sw * 0.08, step=8)
        x += avanco * s + espaco * s
    return x


def nome(d, x, base, altura, grupos=True, cor=TINTA):
    """'FlipPad' em tinta (ou `cor`, nos fundos escuros) + o selo '3D' azul. Devolve a largura usada."""
    sw = altura * 0.155
    fim = palavra(d, "FlipPad", x, base, altura, cor, sw, 1234, "nome" if grupos else None)
    # selo 3D
    sx = fim + altura * 0.12
    sw3 = altura * 0.13
    alt = altura * 0.9
    larg = altura * 1.28
    selo = rotate(rounded_rect(sx, base - alt - altura * 0.02, larg, alt, alt * 0.28), -4, sx + larg / 2, base - alt / 2)
    d.traco(selo, True, fill=AZUL, sw=sw * 0.8, stroke=TINTA, grupo="selo3d" if grupos else None, amp=sw * 0.1)
    palavra(d, "3D", sx + altura * 0.2, base - altura * 0.17, altura * 0.58, PAPEL, sw3, 77, "selo3d" if grupos else None,
            espaco=12)
    return sx + larg - x


# ------------------------------------------------------------------ ilustrações das ferramentas (caixa de 128)
def lapis(d):
    # lápis amarelo na diagonal, ponta embaixo à esquerda
    corpo = [(34, 74), (78, 30), (98, 50), (54, 94)]
    d.traco(corpo, True, fill="#FFC83D", sw=5.5, amp=0.6)
    d.traco([(56, 52), (88, 40)], stroke="#E9A21A", sw=4, amp=0.3)
    d.traco([(44, 84), (76, 72)], stroke="#E9A21A", sw=4, amp=0.3)
    ponta_madeira = [(34, 74), (54, 94), (22, 106)]
    d.traco(ponta_madeira, True, fill="#F3CFA0", sw=5.5, amp=0.5)
    d.traco([(28, 90), (38, 100), (22, 106)], True, fill=TINTA, sw=4, amp=0.2)
    anel = [(78, 30), (98, 50), (104, 44), (84, 24)]
    d.traco(anel, True, fill="#C9CED6", sw=5, amp=0.4)
    borr = [(84, 24), (104, 44), (110, 38), (110, 28), (100, 18), (90, 18)]
    d.traco(borr, True, fill="#F49AAE", sw=5.5, amp=0.5)


def borracha(d):
    bloco = rotate(rounded_rect(22, 44, 86, 44, 9), -24, 64, 66)
    d.traco(bloco, True, fill="#F7A8B8", sw=5.5, amp=0.6)
    manga = rotate(rounded_rect(58, 41, 52, 50, 6), -24, 64, 66)
    d.traco(manga, True, fill="#4E94FF", sw=5.5, amp=0.6)
    d.traco(rotate([(66, 58), (98, 58)], -24, 64, 66), stroke=PAPEL, sw=4, amp=0.3)
    d.traco(rotate([(66, 70), (90, 70)], -24, 64, 66), stroke=PAPEL, sw=4, amp=0.3)
    for x, y in ((18, 104), (30, 110), (42, 106)):
        d.ponto(x, y, 6, "#F7A8B8")
        d.ponto(x, y, 2.2, TINTA)


def mistura(d):
    # uma pincelada que foi esfregada: azul de um lado, amarelo do outro e o verde onde as tintas se misturaram
    ang, cx, cy = -20, 64, 64

    def R(points):
        return rotate(points, ang, cx, cy)

    topo = bezier((14, 50), (40, 38), (88, 44), (116, 40), 18)
    base = bezier((116, 88), (90, 92), (40, 84), (12, 90), 18)
    contorno = topo + base[1:] + bezier((12, 90), (4, 78), (6, 60), (14, 50), 8)[1:]
    # faixas: fronteiras onduladas (a tinta foi puxada da esquerda para a direita)
    f1 = bezier((50, 42), (42, 56), (58, 72), (46, 88), 10)
    f2 = bezier((84, 42), (76, 58), (92, 70), (80, 90), 10)
    azul = bezier((14, 50), (26, 44), (38, 42), (50, 42), 8) + f1[1:] + bezier((46, 88), (32, 88), (20, 90), (12, 90), 8)[1:] + \
        bezier((12, 90), (4, 78), (6, 60), (14, 50), 8)[1:]
    verde = [(50, 42), (84, 42)] + f2[1:] + list(reversed(f1))[1:]
    amarelo = bezier((84, 42), (96, 41), (106, 41), (116, 40), 8) + [(116, 64), (116, 88)] + \
        bezier((116, 88), (104, 89), (92, 90), (80, 90), 8)[1:] + list(reversed(f2))[1:]
    d.traco(R(azul), True, fill=AZUL, stroke="none", sw=0, amp=0)
    d.traco(R(verde), True, fill="#5CC46B", stroke="none", sw=0, amp=0)
    d.traco(R(amarelo), True, fill=ESTRELA, stroke="none", sw=0, amp=0)
    for y in (56, 66, 76):  # riscos do arrasto
        d.traco(R([(24, y), (104, y + 2)]), stroke=BRANCO, sw=3, amp=0.8, opacity="0.55")
    d.traco(R(contorno), True, fill="none", sw=5.5, amp=0.8)
    # uma gota respingada
    d.traco(ellipse(104, 108, 7, 6.5), True, fill="#5CC46B", sw=4, amp=0.3)
    d.traco(ellipse(22, 24, 5, 4.5), True, fill=AZUL, sw=3.5, amp=0.2)


def paleta(d):
    contorno = bezier((20, 70), (12, 30), (70, 8), (104, 26), 20) + bezier((104, 26), (124, 38), (122, 70), (100, 78), 16)[1:] + \
        bezier((100, 78), (86, 82), (88, 96), (94, 104), 10)[1:] + bezier((94, 104), (100, 116), (40, 122), (20, 70), 20)[1:]
    d.traco(contorno, True, fill="#E4B47C", sw=5.5, amp=0.8)
    d.traco(ellipse(76, 92, 8, 7), True, fill="#FFF5E4", sw=4.5, amp=0.3)  # furo do polegar
    for (x, y, cor) in ((38, 50, "#E8553C"), (58, 34, ESTRELA), (82, 32, "#5CC46B"), (100, 48, AZUL), (40, 78, BRANCO)):
        d.traco(ellipse(x, y, 9.5, 8.5), True, fill=cor, sw=4, amp=0.5)


def conta_gotas(d):
    tubo = rotate(rounded_rect(54, 30, 20, 62, 9), 40, 64, 64)
    d.traco(tubo, True, fill="#DFF0FF", sw=5, amp=0.5)
    d.traco(rotate(rounded_rect(51, 14, 26, 22, 10), 40, 64, 64), True, fill="#E8553C", sw=5, amp=0.4)
    d.traco(rotate([(64, 92), (64, 110)], 40, 64, 64), stroke=TINTA, sw=5, amp=0.2)
    d.ponto(30, 106, 11, AZUL)


# ------------------------------------------------------------------ arquivos
def gerar():
    print("Gerando a marca em", SAIDA)
    # 1. símbolo (fundo transparente)
    d = Desenho(512, 512, 1)
    simbolo(d)
    d.salvar("logo-simbolo.svg", "símbolo (bloco de animação com a estrela)")

    # 2. ícone do aplicativo, cantos arredondados (Windows e Linux)
    d = Desenho(512, 512, 2)
    d.traco(rounded_rect(16, 16, 480, 480, 108), True, fill=LARANJA, sw=0, stroke="none", amp=0)
    d.traco(rounded_rect(16, 16, 480, 480, 108), True, fill="none", sw=10, stroke=LARANJA_ESCURO, amp=0, opacity="0.6")
    simbolo(d, 34, 30, 0.87, grupos=False)
    d.salvar("icone-app.svg", "ícone do aplicativo (Windows e Linux)")

    # 3. ícone "cheio" (Android e iOS aplicam a própria máscara): fundo até a borda, símbolo na área segura
    d = Desenho(512, 512, 3)
    d.traco([(0, 0), (512, 0), (512, 512), (0, 512)], True, fill=LARANJA, sw=0, stroke="none", amp=0)
    simbolo(d, 76, 70, 0.70, grupos=False)
    d.salvar("icone-app-cheio.svg", "ícone do aplicativo sem cantos (Android e iOS)")

    # 4. ícone pequeno (16 a 32 px)
    d = Desenho(512, 512, 4)
    d.traco(rounded_rect(8, 8, 496, 496, 96), True, fill=LARANJA, sw=0, stroke="none", amp=0)
    simbolo_pequeno(d, 22, 14, 0.92)
    d.salvar("icone-app-pequeno.svg", "ícone do aplicativo para 16 a 32 px")

    # 5. nome
    d = Desenho(600, 200, 5)
    largura = nome(d, 20, 136, 100)
    d.salvar("logo-nome.svg", "nome FlipPad 3D", (0, 10, largura + 40, 180))

    # 5b. nome para fundos escuros (telas de abertura "no espaço" e em pixel art)
    d = Desenho(600, 200, 5)
    largura = nome(d, 20, 136, 100, cor=PAPEL)
    d.salvar("logo-nome-fundo-escuro.svg", "nome FlipPad 3D para fundos escuros", (0, 10, largura + 40, 180))

    # 6. logo horizontal (barra do aplicativo): símbolo + nome
    d = Desenho(1000, 300, 6)
    simbolo(d, 0, 0, 0.56)
    largura = nome(d, 300, 196, 112)
    d.salvar("logo-horizontal.svg", "logo horizontal (interface)", (40, 40, 300 + largura - 20, 240))

    # 7. logo vertical (telas de abertura e Teatro): símbolo em cima, nome embaixo
    d = Desenho(700, 700, 7)
    simbolo(d, 94, 0, 1.0)
    largura = nome(d, 0, 640, 120)
    d.salvar("logo-vertical.svg", "logo vertical (abertura e Teatro)", (-20, 70, largura + 40, 620))

    # 7b. a mesma, para fundos escuros (o nome em papel claro)
    d = Desenho(700, 700, 7)
    simbolo(d, 94, 0, 1.0)
    largura = nome(d, 0, 640, 120, cor=PAPEL)
    d.salvar("logo-vertical-fundo-escuro.svg", "logo vertical para fundos escuros", (-20, 70, largura + 40, 620))

    # 8. ferramentas
    for nome_arquivo, func, titulo in (("lapis", lapis, "lápis (Pintar)"), ("borracha", borracha, "borracha (Apagar)"),
                                       ("mistura", mistura, "mistura de tinta (Misturar)"), ("paleta", paleta, "paleta de tinta (Cores)"),
                                       ("conta-gotas", conta_gotas, "conta-gotas")):
        d = Desenho(128, 128, sum(map(ord, nome_arquivo)))  # semente estável (hash() muda a cada execução)
        func(d)
        d.salvar(f"ferramentas/{nome_arquivo}.svg", titulo)


if __name__ == "__main__":
    gerar()
