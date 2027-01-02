#!/usr/bin/env python3
"""As letras do japonês, do coreano e do chinês que as telas do FlipPad usam, para aparelhos sem fonte para essas escritas.

    python3 scripts/fontes_cjk.py [NotoSansCJK-Regular.ttc]     refaz PaperCraft/fontes/*.otf (precisa do fonttools)
    python3 scripts/fontes_cjk.py --conferir                    diz se alguma letra das traduções ficou de fora (não precisa da fonte original)

Rode depois de mudar as traduções. A fonte original é a Noto Sans CJK (SIL Open Font License 1.1, ver PaperCraft/fontes/LICENCA-OFL.txt); o
recorte guarda só os caracteres dos arquivos .ts (mais o hiragana, o katakana e a pontuação) e troca o nome da família, como a licença pede.
A fonte do sistema continua sendo a primeira: estas só entram para as letras que ela não tem (LanguageService.cpp).
"""
import io, os, sys, re
import xml.etree.ElementTree as ET

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FOLDER = os.path.join(ROOT, "PaperCraft", "fontes")
# idioma -> (arquivo, família, número da fonte na coleção .ttc)
FONTS = {"ja": ("FlipPadJapones", "FlipPad Japones", 0), "ko": ("FlipPadCoreano", "FlipPad Coreano", 1), "zh_CN": ("FlipPadChines", "FlipPad Chines", 2)}
NAMES = "日本語한국어简体中文動かしてみよう！함께 움직여 봐요!一起来做动画吧！"  # a tela de idiomas mostra estes em qualquer idioma


def letters(code):
    chars = set(map(chr, range(0x20, 0x7F))) | set("　、。・「」『』（）〜：；！？…—–·“”‘’×→↔°½±≈" + NAMES)
    if code == "ja":
        chars |= set(map(chr, range(0x3041, 0x3097))) | set(map(chr, range(0x30A1, 0x30FD)))
    for t in ET.parse(os.path.join(ROOT, "PaperCraft", "i18n", f"flippad_{code}.ts")).getroot().iter("translation"):
        chars |= set("".join(t.itertext()))
    return {c for c in chars if ord(c) >= 0x20}


def cjk(chars):
    return {c for c in chars if re.match(r"[\u1100-\u11ff\u3000-\u9fff\uac00-\ud7a3\uf900-\ufaff\uff00-\uffef]", c)}


def make(source):
    from fontTools import subset
    from fontTools.ttLib import TTFont
    for code, (file, family, number) in FONTS.items():
        options = subset.Options()
        options.layout_features = ["kern", "liga", "ccmp", "locl", "vert", "mark"]
        options.name_IDs = [0, 1, 2, 3, 4, 5, 6, 13, 14]
        options.notdef_outline = True
        options.desubroutinize = False
        options.hinting = False
        font = TTFont(source, fontNumber=number)
        cut = subset.Subsetter(options)
        cut.populate(unicodes=[ord(c) for c in letters(code)])
        cut.subset(font)
        names = {1: family, 2: "Regular", 3: f"{file}-FlipPad", 4: family, 6: file}
        font["name"].names = [n for n in font["name"].names if n.platformID == 3 and n.langID == 0x409 and n.nameID in (0, 5, 13, 14)]
        for i, text in names.items():
            font["name"].setName(text, i, 3, 1, 0x409)
        if "CFF " in font:
            cff = font["CFF "].cff
            cff.fontNames = [file]
            top = cff.topDictIndex[0]
            top.FullName, top.FamilyName = family, family
        font.save(os.path.join(FOLDER, file + ".otf"))
        print(f"{file}.otf: {len(letters(code))} caracteres, {os.path.getsize(os.path.join(FOLDER, file + '.otf')) // 1024} KB")


def check():
    from fontTools.ttLib import TTFont
    bad = 0
    for code, (file, _, _) in FONTS.items():
        have = set(map(chr, TTFont(os.path.join(FOLDER, file + ".otf")).getBestCmap()))
        lost = cjk(letters(code)) - have
        bad += len(lost)
        print(f"{code}: " + ("todas as letras estão na fonte" if not lost else "faltam " + "".join(sorted(lost))))
    return bad


if __name__ == "__main__":
    if "--conferir" not in sys.argv:
        make(sys.argv[1] if len(sys.argv) > 1 else "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc")
    sys.exit(1 if check() else 0)
