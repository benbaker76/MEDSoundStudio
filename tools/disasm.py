#!/usr/bin/env python3
"""Disassemble MED.exe at an address, for functions Hex-Rays decompiled
badly (__usercall garbage, JUMPOUT, code never made into a function).
Calls and global references are annotated with names from
analysis/merged/symbols.json / globals.json.

    disasm.py 0x42AC00 [nbytes=0x400]      (needs pefile, capstone)
"""
import json, os, re, sys
import capstone, pefile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXE = os.path.join(os.path.dirname(ROOT), "MED Soundstudio", "MED.exe")

def main():
    addr = int(sys.argv[1], 16); n = int(sys.argv[2], 0) if len(sys.argv) > 2 else 0x400
    pe = pefile.PE(EXE, fast_load=True); base = pe.OPTIONAL_HEADER.ImageBase
    code = pe.get_data(addr - base, n)
    syms = json.load(open(os.path.join(ROOT, "analysis", "merged", "symbols.json")))
    glob_ = json.load(open(os.path.join(ROOT, "analysis", "merged", "globals.json")))
    def name(v):
        k = "%08X" % v
        if k in syms: return syms[k]["uname"]
        for p in ("dword_", "byte_", "word_", "off_", "unk_", "stru_", "flt_", "dbl_"):
            if p + k[2:] in glob_: return glob_[p + k[2:]]["name"]
        return None
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    for i in md.disasm(code, addr):
        note = []
        for h in re.findall(r"0x[0-9a-f]{6,8}", i.op_str):
            nm = name(int(h, 16))
            if nm: note.append(nm)
        print("%08X  %-8s %-40s %s" % (i.address, i.mnemonic, i.op_str, ("; " + ", ".join(note)) if note else ""))
        if i.mnemonic == "int3": break

if __name__ == "__main__":
    main()
