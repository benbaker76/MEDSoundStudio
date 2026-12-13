#!/usr/bin/env python3
"""Extracts MED.exe's help data for the UI into analysis/resources/en/help.json:

  balloons    the balloon (tooltip) texts by control id: RCDATA 700 and 701,
              records {int16 id; char text[]} up to id 0, id -1 metadata
              (OctaMEDApp::loadBalloonTexts 0x4B72A0; the first text of an
              id wins). Only MED.exe has them (oct_de.dll / oct_fr.dll don't).
  helpTopics  the help topic per dialog / window id, table {id, char*} at
              0xD5A6A8 up to id 0 (OctaMEDApp::loadHelpTopics 0x4B7550)
  ctrlHelp    [id, status string id, name string id] per command, table at
              0xD590F0 up to id -1 (setStatusHelpForId 0x4A9CF0,
              lookupCtrlNameTable 0x4A9C70)

    .venv/bin/python -I tools/extract_help.py      (needs pefile; output committed)
"""
import json, os, struct
import pefile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
# MED_EXE: where MED.exe is when the checkout is not beside "MED Soundstudio" (a worktree)
EXE = os.environ.get("MED_EXE", os.path.join(os.path.dirname(ROOT), "MED Soundstudio", "MED.exe"))
OUT = os.path.join(ROOT, "analysis", "resources", "en", "help.json")


def main():
    pe = pefile.PE(EXE)
    base = pe.OPTIONAL_HEADER.ImageBase

    def rd(a, n):
        return pe.get_data(a - base, n)

    def i32(a):
        return struct.unpack("<i", rd(a, 4))[0]

    def cstr(a):
        return rd(a, 512).split(b"\0")[0].decode("latin1")

    balloons = {}
    for t in pe.DIRECTORY_ENTRY_RESOURCE.entries:
        if t.id != 10:
            continue
        for e in sorted(t.directory.entries, key=lambda e: e.id):
            if e.id not in (700, 701):
                continue
            for lang in e.directory.entries:
                d = pe.get_data(lang.data.struct.OffsetToData, lang.data.struct.Size)
                p = 0
                while p + 2 <= len(d):
                    cid = struct.unpack("<h", d[p:p + 2])[0]
                    if cid == 0:
                        break
                    s = d[p + 2:].split(b"\0")[0]
                    p += 2 + len(s) + 1
                    if cid == -1:
                        continue
                    balloons.setdefault(cid & 0xFFFF, s.decode("latin1"))
    topics = {}
    a = 0xD5A6A8
    while True:
        cid, p = i32(a), i32(a + 4)
        if p and cstr(p):
            topics[cid] = cstr(p)
        a += 8
        if not cid:
            break
    ctrl = []
    a = 0xD590F0
    while i32(a) != -1:
        ctrl.append([i32(a), i32(a + 4), i32(a + 8)])
        a += 12
    out = {"balloons": {str(k): v for k, v in sorted(balloons.items())},
           "helpTopics": {str(k): v for k, v in sorted(topics.items())},
           "ctrlHelp": ctrl}
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        json.dump(out, f, indent=1, ensure_ascii=False)
        f.write("\n")
    print(len(balloons), "balloons,", len(topics), "help topics,", len(ctrl), "command help entries")


if __name__ == "__main__":
    main()
