#!/usr/bin/env python3
"""Makes the UI's icons from Tabler Icons (https://tabler.io/icons, MIT,
Copyright (c) 2020-2024 Pawel Kuna), outline set: modern replacements for
MED's 16x16 toolbar strip (BITMAP 108), as Vortex Tracker 3 does.

    python make_icons.py <tabler>/outline

writes <name>.svg (dark strokes: light menus, and recoloured with Slint's
colorize everywhere else), dark/<name>.svg (light strokes: dark menus), the
menu items' icons (menu/, dark/menu/, menu_icons.json) and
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

# MED's menu commands -> a Tabler icon, shown beside the item in every menu
# (the main menu, the panels' menu rows, the context menus), as Vortex
# Tracker 3's menus have. Written to menu/<tabler name>.svg (and dark/menu/)
# and listed in menu_icons.json for tools/gen_ui.py.
MENU_ICONS = {
 # GUI > Window Theme (a port addition, tools/gen_ui.py)
 41001:"device-desktop", 41002:"sun", 41003:"moon",
 # Settings > Visualizations (a port addition)
 41010:"chart-bar",
 # Help > Visit the MED GitHub page (a port addition)
 41020:"brand-github",
 # main menu: File
 40033:"file", 40031:"folder-open", 40238:"music", 40032:"device-floppy", 40004:"file-export",
 40202:"file-music", 40283:"plug", 40005:"logout",
 # Edit
 40096:"cut", 40097:"copy", 40098:"clipboard", 40036:"backspace",
 40037:"column-remove", 40038:"columns", 40039:"column-insert-right",
 40040:"square-x", 40041:"squares", 40042:"square-plus-2",
 40240:"stack-2", 40079:"replace", 40082:"arrows-split", 40083:"arrows-join",
 # View
 40043:"wave-sine", 40047:"wave-saw-tool", 40046:"binary", 40310:"piano", 40051:"message-2", 40058:"building-warehouse",
 # Insert / Delete
 40059:"square-plus", 40084:"row-insert-bottom", 40068:"file-import", 40061:"column-insert-right", 40062:"columns-3",
 40070:"row-insert-top", 40063:"playlist-add",
 40064:"square-minus", 40249:"square-off", 40071:"trash", 40073:"trash-x", 40065:"column-remove",
 40066:"columns-off", 40072:"row-remove", 40067:"playlist-x",
 # Song
 40081:"list", 40111:"layers-linked", 40078:"playlist", 40077:"list-numbers", 40086:"table-options",
 40112:"adjustments", 40045:"list-details", 40080:"adjustments-horizontal", 40185:"metronome",
 40204:"sparkles", 40203:"adjustments-alt", 40050:"info-circle",
 # MIDI
 40251:"plug-connected", 40252:"keyboard", 40299:"volume", 40256:"refresh", 40115:"tags", 40254:"settings",
 40260:"file-music", 40267:"route", 40257:"power", 40258:"plug-off",
 # Tools
 40056:"arrows-up-down", 40057:"chart-line", 40242:"trending-up", 40243:"stairs-up", 40087:"repeat",
 40088:"arrows-horizontal", 40259:"arrows-vertical",
 # Settings
 40054:"player-play", 40092:"bolt", 40093:"shield", 40076:"device-desktop", 40075:"keyboard", 40244:"keyboard-show",
 40074:"settings", 40291:"dots", 40245:"file-upload", 40246:"device-floppy", 40247:"file-export", 40309:"plug",
 # Help
 40052:"help", 40302:"keyboard", 40311:"piano", 40313:"plug", 40314:"adjustments", 40284:"help-circle",
 40312:"info-circle", 40306:"brand-youtube", 40307:"cpu", 40305:"external-link",
 # GUI, registration
 40278:"info-circle", 40274:"language", 40275:"language", 40276:"language",
 40053:"copyright", 40298:"heart", 40300:"key",
 # sample editor (MENU 127)
 40117:"file", 40118:"folder-open", 40184:"player-record", 40182:"device-floppy", 40119:"trash", 40116:"logout",
 40281:"arrow-back-up", 40282:"arrow-forward-up", 40120:"cut", 40121:"copy", 40122:"clipboard", 40123:"clipboard-check",
 40126:"select-all", 40125:"backspace", 40127:"arrow-bar-to-left", 40128:"arrow-bar-to-right", 40129:"eraser",
 40130:"arrows-left-right", 40131:"flip-vertical", 40132:"cut", 40133:"crop", 40134:"adjustments-horizontal",
 40135:"baseline",
 40136:"player-play", 40137:"arrows-exchange", 40138:"clipboard-x", 40139:"layout-grid-add", 40140:"bell",
 40141:"plus-minus", 40241:"clipboard-text",
 40142:"volume", 40143:"arrows-up-down", 40144:"blend-mode", 40145:"filter", 40146:"repeat", 40147:"grain",
 40148:"notes", 40250:"chart-arcs", 40248:"arrows-horizontal",
 40149:"eye", 40157:"repeat", 40150:"camera", 40151:"history", 40152:"marquee-2", 40153:"zoom-in-area",
 40154:"arrows-maximize", 40155:"arrow-bar-right", 40156:"arrow-bar-left", 40158:"repeat-once",
 40159:"eraser", 40160:"eraser", 40181:"settings",
 # synth editor (MENU 143)
 40186:"file", 40187:"folder-open", 40188:"device-floppy", 40201:"logout",
 40190:"wave-sine", 40191:"triangle", 40192:"wave-square", 40193:"trending-up", 40194:"trending-down",
 40195:"grain", 40196:"eraser", 40197:"volume", 40198:"arrows-horizontal", 40199:"flag", 40200:"transform",
 # instrument pool (MENU 150 / 197)
 40210:"file", 40211:"folder-open", 40212:"device-floppy", 40213:"logout", 40288:"player-play",
 40218:"file-upload", 40219:"file-download", 40234:"files", 40220:"trash", 40221:"plus", 40222:"minus",
 40223:"info-circle", 40235:"list", 40236:"list-details", 40214:"folder-plus", 40215:"folder-x", 40216:"refresh",
 40224:"file-music", 40225:"file-music", 40226:"file-music", 40227:"file-music", 40228:"file-music",
 40229:"file-music", 40230:"file-music", 40231:"file-music", 40232:"file-music", 40237:"file-text",
 # tracker context menu (MENU 181)
 40262:"code-plus",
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

    for folder, colour in (("menu", LIGHT), (os.path.join("dark", "menu"), DARK)):
        os.makedirs(os.path.join(here, folder), exist_ok=True)
        for name in sorted(set(MENU_ICONS.values())):
            with open(os.path.join(here, folder, name + ".svg"), "w", newline="\n") as f:
                f.write('<!-- Tabler Icons (MIT, (c) 2020-2024 Pawel Kuna): %s -->\n' % name)
                f.write('<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" '
                        'fill="none" stroke="%s" stroke-width="2" stroke-linecap="round" '
                        'stroke-linejoin="round">%s</svg>\n' % (colour, body(src, name)))
    with open(os.path.join(here, "menu_icons.json"), "w", newline="\n", encoding="utf-8") as f:
        json.dump({str(k): v for k, v in sorted(MENU_ICONS.items())}, f, indent=0)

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
