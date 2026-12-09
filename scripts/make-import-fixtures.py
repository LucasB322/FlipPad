#!/usr/bin/env python3
"""Gera os arquivos de teste da importação (V.3 fase 7) em tests/data/import/.

Tudo é produzido aqui, do zero: imagens e GIFs desenhados por código (Pillow), fontes com glifos próprios (fontTools:
nenhuma fonte de terceiros, então não há licença a respeitar além da nossa) e tons de áudio (ffmpeg). Os arquivos
gerados ficam no repositório para os testes não dependerem dessas ferramentas; rode este script só para recriá-los.

    pip install pillow fonttools      # e o ffmpeg no PATH (só para os áudios)
    python3 scripts/make-import-fixtures.py
"""
import os
import struct
import subprocess
import sys

from PIL import Image, ImageDraw

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tests", "data", "import")
os.makedirs(OUT, exist_ok=True)


def path(name):
    return os.path.join(OUT, name)


# ------------------------------------------------------------------------------------------------ imagens
def rgba_sample(w=64, h=48):
    """Quadrado vermelho opaco, faixa azul semitransparente (alfa 128) e o resto TRANSPARENTE."""
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rectangle([8, 8, 23, 23], fill=(255, 0, 0, 255))
    d.rectangle([32, 8, 55, 39], fill=(0, 0, 255, 128))
    return im


def images():
    im = rgba_sample()
    im.save(path("alpha.png"))
    im.save(path("alpha.tif"), compression="tiff_lzw")
    im.save(path("alpha.tga"), rle=True)            # 32 bits, RLE
    im.convert("RGB").save(path("plain.tga"))       # 24 bits, sem compressão
    rgb = Image.new("RGB", (64, 48), (240, 200, 40))
    ImageDraw.Draw(rgb).ellipse([10, 6, 54, 42], fill=(30, 90, 200))
    rgb.save(path("photo.jpg"), quality=92)
    # EXIF orientação 6 (girar 90° no sentido horário para exibir): arquivo 64x48, imagem correta 48x64
    exif = Image.Exif()
    exif[0x0112] = 6
    rgb.save(path("rotated-exif.jpg"), quality=92, exif=exif.tobytes())
    # GIF estático com transparência (índice transparente)
    pal = Image.new("P", (32, 32), 0)
    pal.putpalette([0, 0, 0, 255, 0, 0, 0, 255, 0] + [0] * (256 * 3 - 9))
    ImageDraw.Draw(pal).rectangle([8, 8, 23, 23], fill=1)
    pal.save(path("static.gif"), transparency=0)
    # "HEIC": cabeçalho ISO-BMFF com a marca heic (não é uma imagem de verdade: serve para a mensagem de formato)
    with open(path("fake.heic"), "wb") as f:
        f.write(struct.pack(">I", 24) + b"ftypheic" + struct.pack(">I", 0) + b"mif1heic" + b"\0" * 64)
    # PNG truncado (corrompido)
    data = open(path("alpha.png"), "rb").read()
    open(path("corrupt.png"), "wb").write(data[: len(data) // 2])
    # PNG cujo cabeçalho declara 60000 x 60000 (3,6 bilhões de pixels): deve ser recusado SEM alocar
    import zlib

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", 60000, 60000, 8, 6, 0, 0, 0)
    huge = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(b"\0" * 64)) + chunk(b"IEND", b"")
    open(path("huge-header.png"), "wb").write(huge)
    # texto com extensão de imagem
    open(path("not-an-image.png"), "wb").write(b"isto nao e uma imagem\n")


# ------------------------------------------------------------------------------------------------ GIFs animados
def gifs():
    colors = [(220, 40, 40), (40, 160, 60), (40, 80, 220), (240, 200, 40), (160, 60, 200)]
    # 4 quadros com DURAÇÕES DIFERENTES (100, 250, 40, 500 ms) e fundo transparente
    frames = []
    for i in range(4):
        im = Image.new("RGBA", (40, 30), (0, 0, 0, 0))
        ImageDraw.Draw(im).rectangle([4 + i * 8, 6, 11 + i * 8, 23], fill=colors[i] + (255,))
        frames.append(im)
    frames[0].save(path("durations.gif"), save_all=True, append_images=frames[1:], duration=[100, 250, 40, 500],
                   loop=0, disposal=2, transparency=0, optimize=False)
    # 10 quadros de 20 ms (mais rápido que 12 fps): a importação precisa avisar e permitir ajustar o FPS
    fast = []
    for i in range(10):
        im = Image.new("RGB", (24, 24), (255, 255, 255))
        ImageDraw.Draw(im).rectangle([i * 2, 8, i * 2 + 3, 15], fill=(0, 0, 0))
        fast.append(im)
    fast[0].save(path("fast.gif"), save_all=True, append_images=fast[1:], duration=20, loop=0)
    # duração 0 (navegadores tratam como 100 ms)
    zero = [Image.new("RGB", (16, 16), c) for c in colors[:3]]
    zero[0].save(path("zero-delay.gif"), save_all=True, append_images=zero[1:], duration=0, loop=0)
    # quadros PARCIAIS (só o retângulo que muda) sobre um fundo: o decodificador precisa compor cada quadro
    base = Image.new("RGB", (32, 32), (250, 250, 250))
    ImageDraw.Draw(base).rectangle([0, 0, 31, 3], fill=(0, 0, 0))
    seq = [base.copy()]
    for i in range(1, 4):
        im = seq[-1].copy()
        ImageDraw.Draw(im).rectangle([i * 6, 10, i * 6 + 4, 20], fill=colors[i])
        seq.append(im)
    seq[0].save(path("partial.gif"), save_all=True, append_images=seq[1:], duration=[100, 100, 100, 300], loop=0,
                disposal=1, optimize=True)
    # 240 quadros de 320 x 240 (para testar o cancelamento no meio da decodificação)
    longer = []
    for i in range(240):
        im = Image.new("P", (320, 240), 0)
        im.putpalette([255, 255, 255, 30, 30, 30] + [0] * (256 * 3 - 6))
        ImageDraw.Draw(im).ellipse([(i * 3) % 300, 100, (i * 3) % 300 + 20, 120], fill=1)
        longer.append(im)
    longer[0].save(path("long.gif"), save_all=True, append_images=longer[1:], duration=40, loop=0)
    # 3000 x 3000 com 20 quadros: 720 MB descomprimidos (passa do orçamento de memória da importação), arquivo pequeno
    huge = []
    for i in range(20):
        im = Image.new("P", (3000, 3000), 0)
        im.putpalette([200, 220, 255, 0, 0, 0] + [0] * (256 * 3 - 6))
        ImageDraw.Draw(im).rectangle([i * 100, 10, i * 100 + 50, 60], fill=1)
        huge.append(im)
    huge[0].save(path("big.gif"), save_all=True, append_images=huge[1:], duration=100, loop=0)


# ------------------------------------------------------------------------------------------------ fontes próprias
def fonts():
    from fontTools.fontBuilder import FontBuilder
    from fontTools.pens.t2CharStringPen import T2CharStringPen
    from fontTools.pens.ttGlyphPen import TTGlyphPen
    from fontTools.ttLib import TTCollection, TTFont

    letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789"
    order = [".notdef", "space"] + [f"g{ord(c)}" for c in letters]
    cmap = {32: "space"}
    cmap.update({ord(c): f"g{ord(c)}" for c in letters})
    advance = {g: 600 for g in order}
    advance["space"] = 300

    def box(pen, x0, y0, x1, y1):
        pen.moveTo((x0, y0)); pen.lineTo((x0, y1)); pen.lineTo((x1, y1)); pen.lineTo((x1, y0)); pen.closePath()

    def draw(pen, name, bold):
        if name == "space":
            return
        w = 140 if bold else 70
        box(pen, 60, 0, 60 + w, 700)        # haste
        box(pen, 60, 640, 520, 700)         # topo (todas as letras parecidas: o teste é de formato, não de desenho)
        if name != ".notdef":
            code = int(name[1:])
            box(pen, 300, 0, 300 + (code % 5) * 40 + 40, 80)  # pé diferente por letra

    def build(family, style, fs_type, cff, bold=False):
        fb = FontBuilder(1000, isTTF=not cff)
        fb.setupGlyphOrder(order)
        fb.setupCharacterMap(cmap)
        if cff:
            charstrings = {}
            for g in order:
                pen = T2CharStringPen(advance[g], None)
                draw(pen, g, bold)
                charstrings[g] = pen.getCharString()
            fb.setupCFF(f"{family.replace(' ', '')}-{style}", {"FullName": f"{family} {style}"}, charstrings, {})
        else:
            glyphs = {}
            for g in order:
                pen = TTGlyphPen(None)
                draw(pen, g, bold)
                glyphs[g] = pen.glyph()
            fb.setupGlyf(glyphs)
        fb.setupHorizontalMetrics({g: (advance[g], 60) for g in order})
        fb.setupHorizontalHeader(ascent=800, descent=-200)
        fb.setupNameTable({
            "familyName": family,
            "styleName": style,
            "copyright": "Fonte de teste gerada pelo FlipPad (scripts/make-import-fixtures.py)",
            "licenseDescription": f"Fonte de teste do FlipPad; fsType={fs_type}",
            "licenseInfoURL": "https://example.invalid/licenca",
        })
        fb.setupOS2(sTypoAscender=800, sTypoDescender=-200, usWinAscent=800, usWinDescent=200, fsType=fs_type,
                    usWeightClass=700 if bold else 400)
        fb.setupPost()
        if not cff:
            fb.setupDummyDSIG() if hasattr(fb, "setupDummyDSIG") else None
        return fb.font

    build("FlipPad Teste", "Regular", 0, cff=False).save(path("FlipPadTeste-Regular.ttf"))           # instalável
    build("FlipPad Restrita", "Regular", 0x0002, cff=False).save(path("FlipPadRestrita.ttf"))       # restrita
    build("FlipPad Visualizar", "Regular", 0x0004, cff=True).save(path("FlipPadVisualizar.otf"))   # só visualizar/imprimir
    build("FlipPad Editavel", "Regular", 0x0008, cff=True).save(path("FlipPadEditavel.otf"))       # editável (OTF/CFF)
    coll = TTCollection()
    coll.fonts = [TTFont(path("FlipPadTeste-Regular.ttf")), build("FlipPad Teste", "Bold", 0, cff=False, bold=True)]
    coll.save(path("FlipPadTeste.ttc"))
    open(path("corrupt.ttf"), "wb").write(b"\x00\x01\x00\x00" + b"\x00\x05" + b"\xff" * 40)  # diretório de tabelas fora do arquivo


# ------------------------------------------------------------------------------------------------ áudio
def audio():
    def ff(args, name):
        subprocess.run(["ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-f", "lavfi", "-i",
                        "sine=frequency=440:duration=0.25"] + args + [path(name)], check=True)

    ff(["-ac", "2", "-ar", "44100"], "tone.mp3")
    ff(["-ac", "2", "-ar", "44100"], "tone.flac")
    ff(["-ac", "2", "-ar", "44100", "-c:a", "aac"], "tone.m4a")
    ff(["-ac", "2", "-ar", "44100", "-c:a", "aac", "-f", "adts"], "tone.aac")
    ff(["-ac", "2", "-ar", "44100"], "tone.aiff")                         # PCM 16 bits big-endian
    ff(["-ac", "1", "-ar", "22050", "-c:a", "pcm_s24le"], "tone24.wav")
    ff(["-ac", "2", "-ar", "48000", "-c:a", "pcm_f32le"], "tone-float.wav")
    ff(["-ac", "1", "-ar", "8000", "-c:a", "pcm_u8"], "tone8.wav")
    ff(["-ac", "2", "-ar", "44100", "-c:a", "libvorbis"], "tone.ogg")     # formato que o FlipPad NÃO aceita


if __name__ == "__main__":
    only = sys.argv[sys.argv.index("--only") + 1] if "--only" in sys.argv else None  # ex.: --only gifs
    if only in (None, "images"):
        images()
    if only in (None, "gifs"):
        gifs()
    if only in (None, "fonts"):
        fonts()  # o fontTools grava a data de criação: regenerar muda os bytes (não o conteúdo)
    if only in (None, "audio") and "--no-audio" not in sys.argv:
        audio()
    for name in sorted(os.listdir(OUT)):
        print(f"{os.path.getsize(path(name)):>8}  {name}")
