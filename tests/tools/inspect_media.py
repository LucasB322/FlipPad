#!/usr/bin/env python3
"""Leitor INDEPENDENTE para os testes de exportação do FlipPad (V.3 fase 8): usa o Pillow (não o Qt nem o FFmpeg) para
abrir GIFs e imagens e devolve em JSON o que encontrou.

  inspect_media.py gif   ARQUIVO [x,y ...]  -> tamanho, quadros, durações (ms), laço, cores distintas e pixels RGBA
  inspect_media.py image ARQUIVO [x,y ...]  -> formato, modo, tamanho e pixels RGBA
"""
import json
import sys

from PIL import Image, ImageSequence


def main():
    cmd, path = sys.argv[1], sys.argv[2]
    points = [tuple(int(v) for v in p.split(",")) for p in sys.argv[3:]]
    im = Image.open(path)
    if cmd == "gif":
        out = {"format": im.format, "size": list(im.size), "n_frames": getattr(im, "n_frames", 1),
               "loop": im.info.get("loop"), "frames": []}
        colors = set()
        for frame in ImageSequence.Iterator(im):
            rgba = frame.convert("RGBA")
            for c in rgba.getdata():
                if c[3] != 0:
                    colors.add(c[:3])
            out["frames"].append({"duration": frame.info.get("duration"),
                                  "pixels": [list(rgba.getpixel(p)) for p in points]})
        out["distinct_colors"] = len(colors)
        out["colors"] = ["#%02x%02x%02x" % c for c in sorted(colors)][:300]
    else:
        rgba = im.convert("RGBA")
        out = {"format": im.format, "mode": im.mode, "size": list(im.size),
               "pixels": [list(rgba.getpixel(p)) for p in points]}
    print(json.dumps(out))


if __name__ == "__main__":
    main()
