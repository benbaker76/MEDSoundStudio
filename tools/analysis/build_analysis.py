#!/usr/bin/env python3
"""Rebuilds analysis/merged/ and analysis/modules/ from the classification
output (analysis/out/, stage 1) and the decompilation.

    python3 tools/analysis/index_functions.py "MED Soundstudio/MED.c" analysis/funcs_index.json
    python3 tools/analysis/build_analysis.py

merged/symbols.json      every function: name, unique name (uname), module, kind, proto, summary
merged/structs_merged.json  struct evidence from all slices, merged by offset
merged/globals.json      named globals
merged/class_owner.json  which module declares each class (docs/PORTING.md "Layout")
modules/<module>.c       a module's decompiled functions with sub_XXXXXX and
                         known globals renamed, headed by its function list and
                         the other modules' functions it calls
"""
import collections
import glob
import json
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
AN = os.path.join(ROOT, "analysis")
MEDC = os.path.join(os.path.dirname(ROOT), "MED Soundstudio", "MED.c")

# Class names the slices spelled differently (stage 2 decisions).
ALIAS = {"SongPosition": "PlayPosition", "FileReader": "MFile", "ConfigTable": "Config",
         "SettingsRegistry": "ConfigRegistry", "RegistrySettingsStore": "ConfigRegistry",
         "RegistryKey": "MEDRegistryKey", "Window": "MWindow"}
# Modules not ported (third-party, STL, CRT, Qt glue).
SKIP = ("stl", "qtglue", "crt", "thirdparty")
# Ownership overrides: the data model, the errors, and moves decided while reconciling.
OWNER_OVERRIDES = {
    **{c: "core.song" for c in ["Song", "SubSong", "Block", "PlaySeq", "PlaySeqEntry", "PlayPosition", "Instrument",
                                "Sample", "SampleData", "SynthSound", "SynthWave", "TempoSettings", "MidiDump",
                                "CmdCell", "SyncByteBuffer", "HighLifeInstrument"]},
    **{c: "util" for c in ["OM_Error", "OM_Error_File", "OM_Error_Nomem", "OM_Error_Cancel", "OM_EOF",
                           "OM_Error_Misc", "OM_Error_Sys", "OM_Error_DSound", "OM_Error_WaveIn", "OM_Error_WaveOut",
                           "OM_Error_MIDIIn", "OM_Error_MIDIOut", "OM_Error_Kottonen", "OM_Error_Multi"]},
    **{c: "io.config" for c in ["InstrPool", "IPoolDir", "IPoolEntry", "IPoolEntryRef"]},
    "SampleOps": "core.sampleops", "Mp3Decoder": "io.formats",
    "ScanTrack": "core.ops", "ScanUsesExtCmds": "core.ops", "CmdTable": "core.ops",
    "MD5": "vst", "MD5Hash": "vst", "MixGroupFX": "core.mixer", "PluginHost": "core.mixer",
}


def canon(n):
    if "::" in n:
        c, r = n.split("::", 1)
        return ALIAS.get(c, c) + "::" + r
    return n


def load_symbols():
    F = {}
    for p in sorted(glob.glob(os.path.join(AN, "out", "funcs_*.jsonl"))):
        if "foreign" in p:
            continue
        for ln in open(p, encoding="utf-8"):
            o = json.loads(ln)
            a = o["addr"].upper().zfill(8)
            o["name"] = canon(o["name"])
            o["this"] = ALIAS.get(o.get("this"), o.get("this"))
            F[a] = o
    cnt = collections.Counter(o["name"] for o in F.values())
    for a, o in F.items():
        o["uname"] = f"{o['name']}_{a[2:]}" if cnt[o["name"]] > 1 else o["name"]
    return F


def merge_structs():
    S = collections.defaultdict(lambda: {"sources": {}, "fields": collections.defaultdict(list)})
    for p in sorted(glob.glob(os.path.join(AN, "out", "structs_*.json"))):
        sl = p.split("structs_")[1][:-5]
        for k, v in json.load(open(p, encoding="utf-8")).items():
            e = S[ALIAS.get(k, k)]
            e["sources"][sl] = {x: v.get(x) for x in ("identified_by", "size", "vftable", "ondisk")}
            for f in v.get("fields", []):
                o = f.get("off")
                o = -1 if o is None else (o if isinstance(o, int) else int(str(o), 0))
                e["fields"][o].append({"slice": sl, "type": f.get("type"), "name": f.get("name"),
                                       "ev": (f.get("evidence") or [])[:3]})
    return {k: {"sources": e["sources"], "fields": {str(o): e["fields"][o] for o in sorted(e["fields"])}}
            for k, e in S.items()}


def class_owner(F):
    own = collections.defaultdict(collections.Counter)
    for o in F.values():
        if o["module"].split(".")[0] in SKIP or "::" not in o["name"]:
            continue
        c = o["name"].split("::")[0]
        if not c.startswith(("std", "unk_", "boost")):
            own[c][o["module"]] += 1
    owner = {c: cnt.most_common(1)[0][0] for c, cnt in own.items()}
    owner.update(OWNER_OVERRIDES)
    return dict(sorted(owner.items()))


def bundles(F, G):
    idx = {f["addr"]: f for f in json.load(open(os.path.join(AN, "funcs_index.json")))}
    src = open(MEDC, encoding="latin-1").read().split("\n")
    subre = re.compile(r"\b(?:sub|j_sub|nullsub)_([0-9A-F]{6,8})\b")
    glre = re.compile(r"\b((?:dword|word|byte|qword|flt|dbl|off|unk|stru)_[0-9A-F]+)\b")

    def rename(text):
        text = subre.sub(lambda m: F[m.group(1).zfill(8)]["uname"] if m.group(1).zfill(8) in F else m.group(0), text)
        return glre.sub(lambda m: G[m.group(1)]["name"] if m.group(1) in G else m.group(0), text)

    mods = collections.defaultdict(list)
    for a, o in F.items():
        if o["module"].split(".")[0] not in SKIP:
            mods[o["module"]].append(a)
    os.makedirs(os.path.join(AN, "modules"), exist_ok=True)
    for m, addrs in sorted(mods.items()):
        addrs.sort()
        ext, body = {}, []
        for a in addrs:
            o, f = F[a], idx.get(a)
            if not f:
                continue
            text = "\n".join(src[f["start"] - 1:f["end"]])
            for c in subre.findall(text):
                c = c.zfill(8)
                if c in F and F[c]["module"] != m:
                    ext[c] = F[c]
            body.append(f"// ==== {a} {o['uname']}  [{o.get('kind')}, conf {o.get('conf')}]\n"
                        f"// proto: {o.get('proto')}\n// {o.get('summary')}\n" + rename(text))
        hdr = [f"// Module {m}: {len(addrs)} functions. Decompiled MED.exe text with sub_XXXXXX/globals renamed "
               "from analysis/merged/symbols.json.", "// ---- Functions in this module ----"]
        hdr += [f"//   {a} {F[a]['uname']} :: {F[a].get('proto')}" for a in addrs]
        hdr += ["// ---- Functions called from other modules (name, module, proto, summary) ----"]
        hdr += [f"//   {a} {o['uname']} [{o['module']}] :: {o.get('proto')} -- {o.get('summary')}"
                for a, o in sorted(ext.items())]
        with open(os.path.join(AN, "modules", f"{m}.c"), "w", encoding="utf-8") as out:
            out.write("\n".join(hdr) + "\n\n" + "\n\n".join(body) + "\n")


def main():
    os.makedirs(os.path.join(AN, "merged"), exist_ok=True)
    F = load_symbols()
    G = {}
    for p in sorted(glob.glob(os.path.join(AN, "out", "globals_*.json"))):
        for k, v in json.load(open(p, encoding="utf-8")).items():
            if isinstance(v, dict) and v.get("name") and k not in G:
                G[k] = v
    dump = lambda name, obj: json.dump(obj, open(os.path.join(AN, "merged", name), "w", encoding="utf-8"), indent=1)
    dump("symbols.json", F)
    dump("globals.json", G)
    dump("structs_merged.json", merge_structs())
    dump("class_owner.json", class_owner(F))
    bundles(F, G)
    print(len(F), "functions,", len(G), "globals")


if __name__ == "__main__":
    main()
