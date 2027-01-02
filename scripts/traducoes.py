#!/usr/bin/env python3
"""Os idiomas do FlipPad (versão PaperCraft): junta os textos do código, atualiza os arquivos .ts e gera os .qm.

    python3 scripts/traducoes.py            confere: o que falta traduzir, o que sobrou, erros de %1 e %n
    python3 scripts/traducoes.py --atualizar   reescreve PaperCraft/i18n/*.ts com os textos de hoje (o que já estava traduzido fica)
    python3 scripts/traducoes.py --compilar    gera os .qm (precisa do lrelease do Qt; os .qm vão para o repositório)

Os textos ficam em português no código. São reconhecidos: qsTr("...") nas telas; tr("..."), say("..."), SAY_NOOP("...") e
translate("contexto", "...") no C++; e todos os textos visíveis entre "// idiomas: textos desta tabela" e "// idiomas: fim".
Um texto tem uma tradução só, no contexto "FlipPad", valha onde valer. Quando a mesma palavra em português precisa de duas
traduções (Apagar: a borracha e a exclusão), a exceção vai num contexto com o nome do arquivo ou da classe (ver EXCECOES).
"""
import glob, os, re, shutil, subprocess, sys
import xml.etree.ElementTree as ET
from xml.sax.saxutils import escape

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FOLDER = os.path.join(ROOT, "PaperCraft", "i18n")
GENERAL = "FlipPad"
# código -> quantas formas de plural o Qt usa nele (Qt: "Translation Rules for Plural Forms")
LANGUAGES = {"en": 2, "es": 2, "fr": 2, "de": 2, "it": 2, "ja": 1, "ko": 1, "zh_CN": 1, "ru": 3}
# (contexto, texto): a mesma palavra em português com outro sentido naquele arquivo
EXCECOES = [("CleanPuck", "Apagar"), ("ToolPanel", "Apagar"), ("FlipbookBar", "Apagar"), ("MediaLayerPanel", "Recortar"),
            ("LayerPanel", "Nova"), ("TheaterView", "Recentes"), ("FilterPanel", "Gravar"), ("flippad::SelectionController", "Recorte"),
            ("GeneralPage", "1 quadro"), ("EffectCatalog", "Brilho"), ("SplashStyle", "Brilho"),
            ("flippad::AnimationDocument", "Fundo")]

LIT = r'"(?:[^"\\]|\\.)*"'
LITS = LIT + r'(?:\s*' + LIT + r')*'
CALLS = re.compile(r'\b(?:qsTr|QObject::tr|tr|say|later|SAY_NOOP)\(\s*(' + LITS + r')')
CONTEXT_CALLS = re.compile(r'\b(?:qsTranslate|translate|QT_TRANSLATE_NOOP)\(\s*' + LIT + r'\s*,\s*(' + LITS + r')')
BLOCK = re.compile(r'// idiomas: textos desta tabela\n(.*?)// idiomas: fim', re.S)


def unquote(literals):
    out = []
    for m in re.finditer(LIT, literals):
        s = m.group(0)[1:-1]
        s = re.sub(r'\\(u[0-9a-fA-F]{4}|x[0-9a-fA-F]{2}|.)',
                   lambda k: {"n": "\n", "t": "\t", '"': '"', "\\": "\\", "'": "'", "/": "/"}.get(k.group(1))
                   or chr(int(k.group(1)[1:], 16)), s)
        out.append(s)
    return "".join(out)


def visible(text):
    """A regra das tabelas: o que é para ler tem acento, espaço ou começa com maiúscula; as chaves são minúsculas."""
    if re.search(r'[À-ÿ]', text):
        return True
    if " " in text and re.search(r'[A-Za-z]{3,}', text):
        return True
    return bool(re.match(r'^[A-Z][a-z]{2,}', text)) and not re.match(r'^(Ctrl|Shift|Alt|Meta)\+', text)


def without_comments(text):
    out, i, quoted = [], 0, False
    while i < len(text):
        c = text[i]
        if quoted:
            out.append(c)
            if c == "\\" and i + 1 < len(text):
                out.append(text[i + 1])
                i += 1
            elif c == '"':
                quoted = False
        elif c == '"':
            quoted = True
            out.append(c)
        elif text.startswith("//", i) and not text.startswith("// idiomas:", i):
            j = text.find("\n", i)
            i = len(text) if j < 0 else j
            continue
        elif text.startswith("/*", i):
            j = text.find("*/", i)
            i = len(text) if j < 0 else j + 2
            continue
        else:
            out.append(c)
        i += 1
    return "".join(out)


def sources():
    own = sorted(glob.glob(os.path.join(ROOT, "PaperCraft", "qml", "**", "*.qml"), recursive=True))
    names = {os.path.basename(p) for p in own}
    skip = {"Prototipo3D.qml", "CraftBox.qml", "CraftButton.qml", "CraftLift.qml"}  # as que a PaperCraft não usa (MergeQml)
    shared = [p for p in sorted(glob.glob(os.path.join(ROOT, "qml", "*.qml"))) if os.path.basename(p) not in names | skip]
    cpp = []
    for base in ("PaperCraft/src", "src"):
        for ext in ("cpp", "h", "mm"):
            cpp += glob.glob(os.path.join(ROOT, base, "**", "*." + ext), recursive=True)
    return own + shared + sorted(cpp)


def extract():
    found = {}  # texto -> lista de arquivos
    for path in sources():
        text = without_comments(open(path, encoding="utf-8").read())
        name = os.path.relpath(path, ROOT).replace(os.sep, "/")
        hits = [(m.start(1), unquote(m.group(1))) for m in CALLS.finditer(text)]
        hits += [(m.start(1), unquote(m.group(1))) for m in CONTEXT_CALLS.finditer(text)]
        for b in BLOCK.finditer(text):
            hits += [(b.start(1) + m.start(), t) for m in re.finditer(LITS, b.group(1)) if visible(t := unquote(m.group(0)))]
        for _, s in sorted(hits):
            if s and name not in found.setdefault(s, []):
                found[s].append(name)
    return found


def load(code):
    path = os.path.join(FOLDER, f"flippad_{code}.ts")
    table = {}
    if not os.path.exists(path):
        return table
    for context in ET.parse(path).getroot().iter("context"):
        for m in context.iter("message"):
            t = m.find("translation")
            forms = [f.text or "" for f in t.iter("numerusform")] or [t.text or ""]
            if all(forms) and t.get("type") != "unfinished":
                table[(context.findtext("name"), m.findtext("source"))] = forms
    return table


def save(code, wanted, table):
    rows = ['<?xml version="1.0" encoding="utf-8"?>', "<!DOCTYPE TS>", f'<TS version="2.1" language="{code}" sourcelanguage="pt_BR">']
    contexts = {}
    for (context, text), files in wanted.items():
        contexts.setdefault(context, []).append((text, files))
    x = lambda s: escape(s, {'"': "&quot;"})
    for context, messages in contexts.items():
        rows += ["<context>", f"    <name>{x(context)}</name>"]
        for text, files in messages:
            forms = table.get((context, text))
            plural = "%n" in text
            rows.append('    <message numerus="yes">' if plural else "    <message>")
            rows += [f'        <location filename="../../{x(f)}"/>' for f in files[:3]]
            rows.append(f"        <source>{x(text)}</source>")
            state = "" if forms else ' type="unfinished"'
            if plural:
                forms = forms or [""] * LANGUAGES[code]
                rows.append(f"        <translation{state}>")
                rows += [f"            <numerusform>{x(f)}</numerusform>" for f in forms]
                rows.append("        </translation>")
            else:
                rows.append(f"        <translation{state}>{x(forms[0]) if forms else ''}</translation>")
            rows.append("    </message>")
        rows.append("</context>")
    rows.append("</TS>")
    with open(os.path.join(FOLDER, f"flippad_{code}.ts"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(rows) + "\n")


def problems(code, wanted, table):
    out = []
    for (context, text) in wanted:
        forms = table.get((context, text))
        if not forms:
            out.append(f"falta: {text!r}")
            continue
        if "%n" in text and len(forms) != LANGUAGES[code]:
            out.append(f"{len(forms)} formas de plural (são {LANGUAGES[code]}): {text!r}")
        for f in forms:
            places = lambda s: sorted(re.findall(r"%(?:\d|n)", s))
            a, b = places(text), places(f)
            if a != b and not (len(forms) > 1 and [p for p in a if p != "%n"] == [p for p in b if p != "%n"]):
                out.append(f"marcadores diferentes: {text!r} -> {f!r}")
            if f != f.strip() and text == text.strip() and not (code == "fr" and f.startswith(" :")):  # o francês pede o espaço antes de ":"
                out.append(f"espaço sobrando: {f!r}")
    return out


def lrelease():
    for name in filter(None, [os.environ.get("LRELEASE"), "lrelease", "lrelease6", "/usr/lib/qt6/bin/lrelease"]):
        if shutil.which(name):
            return shutil.which(name)
    sys.exit("lrelease não encontrado: instale as ferramentas de idioma do Qt ou aponte LRELEASE")


def main():
    found = extract()
    wanted = {(GENERAL, s): files for s, files in found.items()}
    for context, text in EXCECOES:
        if text in found:
            wanted[(context, text)] = [f for f in found[text] if context.split("::")[-1] in f] or found[text]
    print(f"{len(found)} textos no código")
    bad = 0
    for code in LANGUAGES:
        table = load(code)
        if "--atualizar" in sys.argv:
            save(code, wanted, table)
        issues = problems(code, wanted, table)
        left = [k for k in table if k not in wanted]
        bad += len(issues)
        print(f"  {code:6} {len(wanted) - sum(i.startswith('falta') for i in issues)} de {len(wanted)} traduzidos"
              + (f", {len(left)} que o código não usa mais" if left else ""))
        for i in issues[: 400 if "--tudo" in sys.argv else 8]:
            print("     ", i)
        if "--compilar" in sys.argv:
            # Sem "-compress": o arquivo compactado leva uma lista dos contextos que o lrelease às vezes grava sem a marca de fim.
            # Procurar nela um contexto que não está lá (quase todos os textos ficam no geral) lê a memória depois do arquivo,
            # e no Windows isso fecha o programa.
            subprocess.run([lrelease(), "-silent", "-nounfinished", os.path.join(FOLDER, f"flippad_{code}.ts"), "-qm",
                            os.path.join(FOLDER, f"flippad_{code}.qm")], check=True)
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
