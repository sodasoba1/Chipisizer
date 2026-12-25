#!/usr/bin/env python3
"""Writes src/platform/more_fonts.cpp from fonts of github.com/google/fonts (SIL Open Font License).

usage: tools/embed_fonts.py FOLDER_WITH_GOOGLE_FONTS
Needs fonttools.  Only Latin letters stay in, and of variable fonts one weight.
"""
import io
import sys
from pathlib import Path

from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer

FONTS = [  # name in the code, file, place on the axes
    ("Pixelify", "ofl/pixelifysans/PixelifySans[wght].ttf", {"wght": 500}),
    ("Jersey", "ofl/jersey10/Jersey10-Regular.ttf", {}),
    ("Sixtyfour", "ofl/sixtyfour/Sixtyfour[BLED,SCAN].ttf", {"BLED": 0, "SCAN": 0}),
    ("Handjet", "ofl/handjet/Handjet[ELGR,ELSH,wght].ttf", {"ELGR": 1, "ELSH": 2, "wght": 600}),
    ("Chakra", "ofl/chakrapetch/ChakraPetch-SemiBold.ttf", {}),
    ("Tektur", "ofl/tektur/Tektur[wdth,wght].ttf", {"wdth": 100, "wght": 600}),
    ("Exo", "ofl/exo2/Exo2[wght].ttf", {"wght": 600}),
    ("Teko", "ofl/teko/Teko[wght].ttf", {"wght": 500}),
    ("ZenDots", "ofl/zendots/ZenDots-Regular.ttf", {}),
    ("BlackOps", "ofl/blackopsone/BlackOpsOne-Regular.ttf", {}),
]
LETTERS = list(range(0x20, 0x7F)) + list(range(0xA0, 0x100)) + [
    0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2026, 0x160]


def main() -> None:
    folder = Path(sys.argv[1])
    out = ["// Written by tools/embed_fonts.py.  Do not edit.\n#include \"platform/ui_assets.hpp\"\n\nnamespace recca::platform {\n"]
    for name, file, place in FONTS:
        font = TTFont(folder / file)
        if place:
            font = instancer.instantiateVariableFont(font, place)
        options = subset.Options()
        options.hinting = False
        options.layout_features = []
        options.notdef_outline = True
        options.name_IDs = [0, 1, 2, 13, 14]  # who made it and the license stay
        tool = subset.Subsetter(options)
        tool.populate(unicodes=LETTERS)
        tool.subset(font)
        data = io.BytesIO()
        font.save(data)
        raw = data.getvalue()
        out.append(f"\nconst unsigned char k{name}File[] = {{\n")
        for at in range(0, len(raw), 32):
            out.append(",".join(str(byte) for byte in raw[at:at + 32]) + ",\n")
        out.append(f"}};\nconst std::size_t k{name}FileSize = sizeof(k{name}File);\n")
        print(name, len(raw))
    out.append("\n} // namespace recca::platform\n")
    (Path(__file__).resolve().parent.parent / "src/platform/more_fonts.cpp").write_text("".join(out))


main()
