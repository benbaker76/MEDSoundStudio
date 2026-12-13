#!/usr/bin/env python3
"""Makes the UI's icons from Tabler Icons (https://tabler.io/icons, MIT,
Copyright (c) 2020-2024 Pawel Kuna), outline set: modern replacements for
MED's 16x16 toolbar strip (BITMAP 108), as Vortex Tracker 3 does.

    python make_icons.py <tabler>/outline

writes <name>.svg (dark strokes: light menus, and recoloured with Slint's
colorize everywhere else), dark/<name>.svg (light strokes: dark menus) and
toolbars.json (MED's three toolbars, as tools/extract_toolbars.py read them
from MED.exe, each button given its icon) next to this script.
"""
import json
import os
import re
import sys

# our name: Tabler's name, or a path of our own drawn in Tabler's style
# (24 x 24, stroke 2, round caps); "rot90:" turns it a quarter clockwise.
# Names shared with Vortex Tracker 3 mean the same thing there.
ICONS = {
    # file
    "open": "folder-open",
    "save": "device-floppy",
    # transport (VT3's: from-start has the bar; the block ones point down)
    "play-from-start": "path:M5 4v16|M9 4v16l12 -8l-12 -8",
    "play": "player-play",
    "play-pattern-from-start": "rot90:path:M5 4v16|M9 4v16l12 -8l-12 -8",
    "play-pattern": "rot90:player-play",
    "stop": "player-stop",
    # editing modes
    "edit-mode": "pencil",
    "spacing": "space",
    "chords": "notes",
    # windows
    "sample-editor": "wave-sine",
    "synth-editor": "wave-saw-tool",
    "highlife-editor": "piano",
    "load-instrument": "file-import",
    "instrument-properties": "adjustments-horizontal",
    "instrument-pool": "building-warehouse",
    "block-list": "list-numbers",
    "block-properties": "table-options",
    "playing-sequence": "playlist",
    "section-sequence": "layers-linked",
    # sample editor
    "cut": "cut",
    "copy": "copy",
    "paste": "clipboard",
    "clear": "eraser",
    "invert-phase": "flip-vertical",
    "reverse": "arrows-left-right",
    "delete": "backspace",
    "freehand": "scribble",
    "play-display": "player-play",
    "play-selection": "player-track-next",
    "zoom-in": "zoom-in",
    "zoom-out": "zoom-out",
    "show-selection": "zoom-in-area",
    "show-all": "arrows-maximize",
    "select-display": "marquee-2",
    "copy-sample": "clipboard-copy",
    "paste-sample": "clipboard-plus",
    "record": "player-record",
    # instrument pool
    "pool-open": "folder-open",
    "pool-save": "device-floppy",
    "pool-save-instrument": "file-download",
    "pool-delete": "trash",
    "pool-properties": "info-circle",
    "folder-new": "folder-plus",
    "folder-delete": "folder-x",
    "pool-load": "file-upload",
    # VST configuration (VstConfig's :/reload.png, :/folder_empty.png); added by ui-vst-midi
    "rescan": "refresh",
    "folder": "folder",
}

# MED.exe's toolbar commands -> our icon. The buttons' order, separators,
# gaps (room MED left for a combo box), checkable style and tooltips come
# from analysis/resources/en/toolbars.json (tools/extract_toolbars.py).
COMMAND_ICONS = {
    # main window
    40031: "open", 40032: "save",
    40089: "play-from-start", 40028: "play", 40030: "play-pattern-from-start", 40091: "play-pattern",
    40029: "stop",
    40104: "load-instrument", 40106: "instrument-pool", 40105: "instrument-properties",
    40100: "sample-editor", 40101: "synth-editor", 40310: "highlife-editor",
    40099: "edit-mode", 40102: "spacing", 40103: "chords",
    40110: "section-sequence", 40109: "playing-sequence", 40107: "block-list", 40108: "block-properties",
    # sample editor
    113: "open", 114: "save",
    40161: "cut", 40162: "copy", 40163: "paste", 40179: "copy-sample", 40180: "paste-sample",
    40167: "delete", 40170: "play-display", 40171: "play-selection", 40183: "record",
    40176: "show-selection", 40174: "zoom-in", 40175: "zoom-out", 40177: "show-all", 40178: "select-display",
    40164: "clear", 40165: "invert-phase", 40166: "reverse", 40168: "freehand",
    # instrument pool
    109: "pool-open", 110: "pool-save", 40233: "pool-load",
    40205: "pool-save-instrument", 40206: "pool-delete", 40207: "pool-properties",
    40208: "folder-new", 40209: "folder-delete",
}

LIGHT, DARK = "#333333", "#D0D0D0"  # as Vortex Tracker 3's Light and Dark themes


def body(src, spec):
    if spec.startswith("rot90:"):
        return '<g transform="rotate(90 12 12)">%s</g>' % body(src, spec[6:])
    if spec.startswith("path:"):
        return "".join('<path d="%s"/>' % d for d in spec[5:].split("|"))
    text = open(os.path.join(src, spec + ".svg"), encoding="utf-8").read()
    inner = re.search(r"<svg[^>]*>(.*)</svg>", text, re.S).group(1)
    return re.sub(r"\s+", " ", inner).strip()


def main():
    src = sys.argv[1]
    here = os.path.dirname(os.path.abspath(__file__))
    os.makedirs(os.path.join(here, "dark"), exist_ok=True)
    for name, spec in ICONS.items():
        b = body(src, spec)
        for folder, colour in (("", LIGHT), ("dark", DARK)):
            with open(os.path.join(here, folder, name + ".svg"), "w", newline="\n") as f:
                f.write('<!-- Tabler Icons (MIT, (c) 2020-2024 Pawel Kuna): %s -->\n' % spec)
                f.write('<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" '
                        'fill="none" stroke="%s" stroke-width="2" stroke-linecap="round" '
                        'stroke-linejoin="round">%s</svg>\n' % (colour, b))

    src_bars = os.path.join(here, "..", "..", "..", "analysis", "resources", "en", "toolbars.json")
    bars = json.load(open(src_bars, encoding="utf-8"))["toolbars"]
    for rows in bars.values():
        for r in rows:
            if "command" in r:
                r["icon"] = COMMAND_ICONS[r["command"]]  # KeyError: a button with no icon chosen
    with open(os.path.join(here, "toolbars.json"), "w", newline="\n", encoding="utf-8") as f:
        json.dump(bars, f, indent=1, ensure_ascii=False)
    print(len(ICONS), "icons,", sum(len(v) for v in bars.values()), "toolbar entries")


if __name__ == "__main__":
    main()
