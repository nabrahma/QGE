"""Makes assets/letters/cjk.ttc, the Chinese and Japanese letters that `qge cook` takes the ones of a game from. Run by hand, once:

    python3 tools/make_letters.py NotoSansCJK-Regular.ttc Unihan_OtherMappings.txt

The first file is Noto Sans CJK 2.004 (https://github.com/notofonts/noto-cjk, Debian: fonts-noto-cjk), the second belongs to Unicode's
Unihan database (Debian: unicode-data). It needs the Python package fontTools, which nothing else in QGE does.

Out come three fonts in one file that share their outlines: simplified Chinese, Japanese, traditional Chinese, in this order. The same
character often looks a little different in each. Which characters: all of GB 2312 and of China's table of 8105 characters in general use, all of
JIS X 0208 with Japan's Joyo and Jinmeiyo kanji, and the common half of Big5. A font that lacks a character of another one has that one's form. The long dash is drawn anew."""
import bz2
import sys
from pathlib import Path

from fontTools.pens.cu2quPen import Cu2QuPen
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.ttLib import TTCollection, TTFont, newTable
from fontTools.ttLib.tables._c_m_a_p import CmapSubtable

ORDER = ("SC", "JP", "TC")
LARGEST_ERROR = 0.8                                        # of 1000 units per em, when a cubic curve becomes quadratic ones


def table_of(encoding, first, last):
    """Every character of an encoding with two bytes."""
    out = set()
    for a in range(first, last + 1):
        for b in range(0x40, 0xFF):
            try:
                text = bytes([a, b]).decode(encoding)
            except UnicodeDecodeError:
                continue
            if len(text) == 1:
                out.add(ord(text))
    return out


def unihan(path):
    out = {"kTGH": set(), "kJoyoKanji": set(), "kJinmeiyoKanji": set()}
    opener = bz2.open if path.endswith(".bz2") else open
    with opener(path, "rt", encoding="utf-8") as file:
        for line in file:
            parts = line.split("\t")
            if len(parts) == 3 and parts[1] in out:
                out[parts[1]].add(int(parts[0][2:], 16))
    return out


def main(source, mappings):
    target = Path(__file__).resolve().parent.parent / "assets/letters/cjk.ttc"
    lists = unihan(mappings)
    signs = {c for first, last in ((0x3000, 0x303F), (0x3041, 0x30FF), (0x31F0, 0x31FF), (0xFF01, 0xFFEE)) for c in range(first, last + 1)}  # all kana, wide and narrow forms
    own = {"SC": table_of("gb2312", 0xA1, 0xFE) | lists["kTGH"],
           "JP": table_of("euc_jp", 0xA1, 0xFE) | lists["kJoyoKanji"] | lists["kJinmeiyoKanji"] | signs,
           "TC": table_of("big5", 0xA1, 0xC6)}
    fonts = {font["name"].getDebugName(1): font for font in TTCollection(source, lazy=True).fonts}
    fonts = {key: fonts[f"Noto Sans CJK {key}"] for key in ORDER}
    maps = {key: fonts[key].getBestCmap() for key in ORDER}
    everything = set().union(*own.values())
    chosen = {}
    for key in ORDER:
        chosen[key] = {}
        for c in sorted(everything):
            for other in (key, *ORDER):
                if c in own[other] and c in maps[other]:
                    chosen[key][c] = maps[other][c]
                    break
    first = fonts["SC"]
    outlines, metrics = first.getGlyphSet(), first["hmtx"].metrics
    for key in ORDER:                                      # two long dashes are one line in Chinese, so they reach from edge to edge
        chosen[key][0x2014] = chosen[key][0x2015] = "a long dash"
    names = [".notdef"] + sorted({name for one in chosen.values() for name in one.values()} - {".notdef", "a long dash"}, key=first.getGlyphID) + ["a long dash"]
    short = {name: ".notdef" if i == 0 else f"g{i}" for i, name in enumerate(names)}
    glyphs = {}
    for name in names:
        pen = TTGlyphPen(None)
        if name == "a long dash":
            pen.moveTo((0, 349)), pen.lineTo((0, 411)), pen.lineTo((1000, 411)), pen.lineTo((1000, 349)), pen.closePath()
        else:
            outlines[name].draw(Cu2QuPen(pen, LARGEST_ERROR, reverse_direction=True))
        glyphs[short[name]] = pen.glyph(dropImpliedOnCurves=True)

    made = TTCollection()
    for key in ORDER:
        font = TTFont(sfntVersion="\0\1\0\0", recalcTimestamp=False)
        font.setGlyphOrder([short[name] for name in names])
        font["head"] = first["head"]
        font["head"].glyphDataFormat = 0
        font["hhea"], font["name"], font["maxp"] = first["hhea"], fonts[key]["name"], newTable("maxp")
        font["name"].names = [n for n in font["name"].names if n.nameID in (0, 1, 2, 4, 5, 6, 13, 14) and n.platformID == 3 and n.langID == 0x409]
        font["maxp"].tableVersion, font["maxp"].numGlyphs = 0x00010000, len(names)
        for field in ("maxZones", "maxTwilightPoints", "maxStorage", "maxFunctionDefs", "maxInstructionDefs", "maxStackElements", "maxSizeOfInstructions", "maxComponentElements"):
            setattr(font["maxp"], field, 0)
        font["glyf"], font["loca"], font["hmtx"], font["cmap"] = newTable("glyf"), newTable("loca"), newTable("hmtx"), newTable("cmap")
        font["glyf"].glyphs, font["glyf"].glyphOrder = glyphs, font.getGlyphOrder()
        font["hmtx"].metrics = {short[name]: (metrics[name][0] if name in metrics else 1000, getattr(glyphs[short[name]], "xMin", 0)) for name in names}
        cmap = CmapSubtable.newSubtable(12)
        cmap.platformID, cmap.platEncID, cmap.language, cmap.format, cmap.reserved, cmap.length, cmap.nGroups = 3, 10, 0, 12, 0, 0, 0
        cmap.cmap = {c: short[name] for c, name in chosen[key].items()}
        font["cmap"].tableVersion, font["cmap"].tables = 0, [cmap]
        made.fonts.append(font)
    target.parent.mkdir(exist_ok=True)
    made.save(str(target))
    print(f"{target}: {target.stat().st_size} bytes, {len(names)} glyphs, {len(chosen['SC'])} characters")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
