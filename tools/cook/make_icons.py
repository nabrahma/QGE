"""Cuts the icons the editor uses out of Lucide's font and writes src/ui/icons.h.

Only run this to add an icon. It needs fontTools (pip install fonttools) and Lucide's release zip, unpacked:
    python tools/cook/make_icons.py <folder with lucide.ttf and codepoints.json>
The icons get the code points U+E000 and up in the order of ICONS, so only add names at the end.
"""
import json
import sys
from pathlib import Path

from fontTools import subset
from fontTools.ttLib import TTFont

ROOT = Path(__file__).resolve().parents[2]
ICONS = """play pause square step-forward rewind folder folder-open file file-code file-text image box volume-2 lightbulb sun camera
user map-pin plus x minus check chevron-right chevron-down chevron-left chevron-up search save undo-2 redo-2 trash-2 copy settings
grid-3x3 move rotate-cw scaling magnet eye eye-off lock lock-open circle-alert triangle-alert info terminal code gamepad-2 layers
package house external-link refresh-cw ellipsis grip-vertical stamp type text-cursor-input square-dashed mouse-pointer-2 hand clock
history star sparkles swords file-plus folder-plus pencil download zoom-in crosshair bot palette music circle list
sliders-horizontal panel-left maximize-2 keyboard circle-help flame book-open replace clapperboard door-open footprints
cylinder cone globe drama scan-search command arrow-right arrow-up arrow-down frame""".split()


def main(folder):
    points = json.loads((folder / "codepoints.json").read_text(encoding="utf-8"))
    missing = [name for name in ICONS if name not in points]
    if missing:
        sys.exit("not in this release: " + " ".join(missing))
    if len(ICONS) > 128:
        sys.exit("font.cpp cooks 128 icons at most")
    font = TTFont(folder / "lucide.ttf")
    for tag in ("GSUB", "GPOS", "GDEF"):            # ligatures from names to icons; nobody needs them
        if tag in font:
            del font[tag]
    options = subset.Options(layout_features=[], hinting=False, glyph_names=False, notdef_outline=True, name_IDs=["*"])
    cutter = subset.Subsetter(options)
    cutter.populate(unicodes=[points[name] for name in ICONS])
    cutter.subset(font)
    old = font.getBestCmap()
    for table in font["cmap"].tables:
        table.cmap = {0xE000 + i: old[points[name]] for i, name in enumerate(ICONS)} if table.isUnicode() else {}
    font["cmap"].tables = [table for table in font["cmap"].tables if table.cmap and table.format in (4, 12)]
    font["head"].modified = font["head"].created    # the same file from every run
    font.recalcTimestamp = False
    font.save(ROOT / "assets/fonts/lucide.ttf")

    lines = ["// Made by tools/cook/make_icons.py. The icons are letters of assets/fonts/lucide.ttf, for ui_icon and text in FONT_ICONS.",
             "#ifndef QGE_UI_ICONS_H", "#define QGE_UI_ICONS_H"]
    for i, name in enumerate(ICONS):
        code = "".join(f"\\x{byte:02X}" for byte in chr(0xE000 + i).encode())
        lines.append(f'#define ICON_{name.replace("-", "_").upper():<18} "{code}"')
    header = ROOT / "src/ui/icons.h"
    header.parent.mkdir(exist_ok=True)
    header.write_text("\n".join(lines + ["#endif", ""]), encoding="utf-8", newline="\n")
    print(f"{len(ICONS)} icons, {(ROOT / 'assets/fonts/lucide.ttf').stat().st_size} bytes")


if __name__ == "__main__":
    main(Path(sys.argv[1]))
