#!/usr/bin/env python3
"""MED.exe's toolbars, from its TBBUTTON arrays, with each command's tooltip
(title, description) from the command/string table at 0xD590F0.

    extract_toolbars.py MED.exe resources.json out.json   (needs pefile)
"""
import json, struct, sys
import pefile

BARS = [("main", 0xD5AA00, 79), ("sampleed", 0xD56DB0, 79), ("pool", 0xD53690, 82)]
TIP_TABLE, TIP_END = 0xD590F0, 0xD59A68   # (command, description id, title id) triples

def main(exe, resjson, out):
    pe = pefile.PE(exe, fast_load=True); base = pe.OPTIONAL_HEADER.ImageBase
    rd = lambda va, n: pe.get_data(va - base, n)
    S = json.load(open(resjson, encoding="utf-8"))["strings"]
    tips = {}
    for va in range(TIP_TABLE, TIP_END, 12):
        c, d, t = struct.unpack("<3I", rd(va, 12))
        tips[c] = [S.get(str(t), ""), S.get(str(d), "")]
    res = {}
    for name, va, n in BARS:
        b = rd(va, 20 * n); rows = []; gap = 0
        for i in range(n):
            img, cmd, state, style = struct.unpack_from("<iiBB", b, i * 20)
            if style & 1:      # TBSTYLE_SEP
                gap += 1; continue
            if gap: rows.append({"separator": True} if gap == 1 else {"gap": gap}); gap = 0
            rows.append({"command": cmd, "image": img, "checkable": bool(style & 2),
                         "title": tips.get(cmd, ["", ""])[0], "description": tips.get(cmd, ["", ""])[1]})
        res[name] = rows
    json.dump({"toolbars": res, "tooltips": {str(k): v for k, v in sorted(tips.items())}},
              open(out, "w", encoding="utf-8"), indent=1, ensure_ascii=False)
    print({k: len(v) for k, v in res.items()}, len(tips), "tooltips")

if __name__ == "__main__":
    main(*sys.argv[1:4])
