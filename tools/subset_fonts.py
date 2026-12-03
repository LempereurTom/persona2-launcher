"""Sous-ensemble des polices OFL embarquées dans le launcher.

Usage : python tools/subset_fonts.py <dossier_sources> launcher/assets/fonts

Les sources viennent de github.com/google/fonts (dossier ofl/). On ne garde que
le latin (FR, EN, IT, ES, DE, PT-BR), la ponctuation, les flèches et les deux
kanji des tampons (罪, 罰), pour tenir le budget de taille de l'exe.
"""
import sys
from pathlib import Path

from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer

LATIN = (
    "U+0020-007E,U+00A0-017F,U+0192,U+0218-021B,U+02BB-02BC,U+02C6,U+02DA,U+02DC,"
    "U+1E9E,U+2000-206F,U+2070-209F,U+20AC,U+2100-215F,U+2190-21FF,U+2212,U+2215,"
    "U+2022,U+2026,U+2122,U+25A0-25FF,U+2600-26FF"
)
KANJI = ",U+7F6A,U+7F70"  # 罪 罰

FONTS = {
    "Anton-Regular.ttf": LATIN,
    "Barlow-Medium.ttf": LATIN,
    "Barlow-SemiBold.ttf": LATIN,
    "Barlow-Bold.ttf": LATIN,
    "BarlowCondensed-SemiBold.ttf": LATIN,
    "BarlowCondensed-Bold.ttf": LATIN,
    "DelaGothicOne-Regular.ttf": LATIN + KANJI,
    "NotoSans.ttf": LATIN + ",U+0370-03FF,U+0400-04FF",
}


def main() -> None:
    src, dst = Path(sys.argv[1]), Path(sys.argv[2])
    dst.mkdir(parents=True, exist_ok=True)
    for name, ranges in FONTS.items():
        font = TTFont(src / name)
        if "fvar" in font:  # Noto Sans variable : on fige une graisse
            font = instancer.instantiateVariableFont(font, {"wght": 500, "wdth": 100})
        opts = subset.Options()
        opts.layout_features = ["kern", "liga", "locl", "ccmp", "mark", "mkmk"]
        opts.name_IDs = ["*"]
        opts.notdef_outline = True
        sub = subset.Subsetter(opts)
        unicodes = []
        for part in ranges.split(","):
            part = part.strip()[2:]
            if "-" in part:
                a, b = part.split("-")
                unicodes.extend(range(int(a, 16), int(b, 16) + 1))
            else:
                unicodes.append(int(part, 16))
        sub.populate(unicodes=unicodes)
        sub.subset(font)
        out = dst / name
        font.save(out)
        print(f"{name}: {out.stat().st_size // 1024} Ko")


if __name__ == "__main__":
    main()
