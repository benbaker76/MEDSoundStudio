#!/usr/bin/env python3
"""Dump MED.exe's (or a language DLL's) Win32 UI resources: dialogs, menus,
string tables, toolbar, bitmaps, icons. Output: <out>/resources.rc (readable),
<out>/resources.json (for generating .slint), <out>/bitmaps/*.png.
Usage: extract_resources.py MED.exe outdir   (needs pefile, pillow)"""
import io, json, os, struct, sys
import pefile

RT_BITMAP, RT_ICON, RT_MENU, RT_DIALOG, RT_STRING, RT_ACCEL, RT_GROUP_ICON, RT_TOOLBAR = 2, 3, 4, 5, 6, 9, 14, 241
CLASS_ATOMS = {0x80: 'BUTTON', 0x81: 'EDIT', 0x82: 'STATIC', 0x83: 'LISTBOX', 0x84: 'SCROLLBAR', 0x85: 'COMBOBOX'}

class R:
    def __init__(s, b, o=0): s.b, s.o = b, o
    def u8(s): v = s.b[s.o]; s.o += 1; return v
    def u16(s): v = struct.unpack_from('<H', s.b, s.o)[0]; s.o += 2; return v
    def i16(s): v = struct.unpack_from('<h', s.b, s.o)[0]; s.o += 2; return v
    def u32(s): v = struct.unpack_from('<I', s.b, s.o)[0]; s.o += 4; return v
    def align(s, n=4): s.o = (s.o + n - 1) & ~(n - 1)
    def wstr(s):
        e = s.o
        while struct.unpack_from('<H', s.b, e)[0]: e += 2
        v = s.b[s.o:e].decode('utf-16le'); s.o = e + 2; return v
    def sz_or_ord(s):
        w = struct.unpack_from('<H', s.b, s.o)[0]
        if w == 0: s.o += 2; return ''
        if w == 0xFFFF: s.o += 2; return s.u16()
        return s.wstr()

def parse_dialog(b):
    r = R(b)
    ex = struct.unpack_from('<HH', b, 0) == (1, 0xFFFF)
    d = {'ex': ex}
    if ex:
        r.u16(); r.u16(); d['helpId'] = r.u32(); d['exStyle'] = r.u32(); d['style'] = r.u32()
    else:
        d['style'] = r.u32(); d['exStyle'] = r.u32()
    n = r.u16(); d['x'], d['y'], d['cx'], d['cy'] = r.i16(), r.i16(), r.i16(), r.i16()
    d['menu'] = r.sz_or_ord(); d['class'] = r.sz_or_ord(); d['caption'] = r.wstr()
    if d['style'] & 0x40 or d['style'] & 0x48:  # DS_SETFONT / DS_SHELLFONT
        d['fontSize'] = r.u16()
        if ex: d['fontWeight'] = r.u16(); d['italic'] = r.u8(); d['charset'] = r.u8()
        d['font'] = r.wstr()
    ctrls = []
    for _ in range(n):
        r.align(4); c = {}
        if ex:
            c['helpId'] = r.u32(); c['exStyle'] = r.u32(); c['style'] = r.u32()
        else:
            c['style'] = r.u32(); c['exStyle'] = r.u32()
        c['x'], c['y'], c['cx'], c['cy'] = r.i16(), r.i16(), r.i16(), r.i16()
        c['id'] = r.u32() if ex else r.u16()
        cl = r.sz_or_ord(); c['class'] = CLASS_ATOMS.get(cl, cl) if isinstance(cl, int) else cl
        c['text'] = r.sz_or_ord()
        extra = r.u16(); r.o += extra
        ctrls.append(c)
    d['controls'] = ctrls
    return d

def parse_menu(b):
    r = R(b); ver = r.u16(); hdr = r.u16()
    def items_std():
        out = []
        while True:
            fl = r.u16()
            if fl & 0x10:  # MF_POPUP
                it = {'text': r.wstr(), 'flags': fl, 'items': items_std()}
            else:
                it = {'id': r.u16(), 'flags': fl, 'text': r.wstr()}
            out.append(it)
            if fl & 0x80: return out  # MF_END
    def items_ex():
        out = []
        while True:
            r.align(4); typ, state, mid, res = r.u32(), r.u32(), r.u32(), r.u16()
            it = {'type': typ, 'state': state, 'id': mid, 'text': r.wstr()}
            if res & 1: r.align(4); r.u32(); it['items'] = items_ex()
            out.append(it)
            if res & 0x80: return out
    if ver == 1: r.o = 4 + hdr; return items_ex()
    return items_std()

def parse_strings(block_id, b):
    r = R(b); out = {}
    for i in range(16):
        n = r.u16()
        if n: out[(block_id - 1) * 16 + i] = b[r.o:r.o + 2 * n].decode('utf-16le')
        r.o += 2 * n
    return out

def parse_accel(b):
    out = []
    for o in range(0, len(b), 8):
        fl, key, cmd, _ = struct.unpack_from('<HHHH', b, o); out.append({'flags': fl, 'key': key, 'cmd': cmd})
        if fl & 0x80: break
    return out

def parse_toolbar(b):
    ver, w, h, n = struct.unpack_from('<HHHH', b, 0)
    return {'width': w, 'height': h, 'buttons': list(struct.unpack_from('<%dH' % n, b, 8))}

def bmp_to_png(dib, path):
    from PIL import Image
    hdr = struct.unpack_from('<IiiHHI', dib, 0); size, bpp, comp = hdr[0], hdr[4], hdr[5]
    ncol = struct.unpack_from('<I', dib, 32)[0] or (1 << bpp if bpp <= 8 else 0)
    if comp == 3: ncol = 3
    off = 14 + size + ncol * 4
    fh = b'BM' + struct.pack('<IHHI', 14 + len(dib), 0, 0, off)
    Image.open(io.BytesIO(fh + dib)).save(path)

def rc_text(res):
    L = []
    def esc(t): return str(t).replace('\\', '\\\\').replace('"', '""').replace('\n', '\\n').replace('\t', '\\t')
    for did, d in res['dialogs'].items():
        L.append(f'{did} DIALOG{"EX" if d["ex"] else ""} {d["x"]}, {d["y"]}, {d["cx"]}, {d["cy"]}')
        L.append(f'STYLE 0x{d["style"]:08X}  EXSTYLE 0x{d["exStyle"]:08X}')
        if d['caption']: L.append(f'CAPTION "{esc(d["caption"])}"')
        if 'font' in d: L.append(f'FONT {d["fontSize"]}, "{d["font"]}"')
        if d['menu']: L.append(f'MENU {d["menu"]}')
        if d['class']: L.append(f'CLASS "{d["class"]}"')
        L.append('BEGIN')
        for c in d['controls']:
            L.append(f'    CONTROL "{esc(c["text"])}", {c["id"]}, "{c["class"]}", 0x{c["style"]:08X}, {c["x"]}, {c["y"]}, {c["cx"]}, {c["cy"]}, 0x{c["exStyle"]:08X}')
        L.append('END\n')
    def menu(items, ind):
        for it in items:
            if 'items' in it:
                L.append(' ' * ind + f'POPUP "{esc(it["text"])}"'); L.append(' ' * ind + 'BEGIN'); menu(it['items'], ind + 4); L.append(' ' * ind + 'END')
            elif not it['text'] and not it.get('id'): L.append(' ' * ind + 'MENUITEM SEPARATOR')
            else: L.append(' ' * ind + f'MENUITEM "{esc(it["text"])}", {it.get("id")}  // flags 0x{it.get("flags", it.get("state", 0)):X}')
    for mid, m in res['menus'].items():
        L.append(f'{mid} MENU'); L.append('BEGIN'); menu(m, 4); L.append('END\n')
    L.append('STRINGTABLE\nBEGIN')
    for k, v in sorted(res['strings'].items()): L.append(f'    {k}, "{esc(v)}"')
    L.append('END\n')
    for aid, a in res['accelerators'].items():
        L.append(f'{aid} ACCELERATORS\nBEGIN')
        for e in a: L.append(f'    0x{e["key"]:X}, {e["cmd"]}, flags 0x{e["flags"]:X}')
        L.append('END\n')
    for tid, t in res['toolbars'].items():
        L.append(f'{tid} TOOLBAR {t["width"]}, {t["height"]}\nBEGIN')
        for btn in t['buttons']: L.append('    SEPARATOR' if btn == 0 else f'    BUTTON {btn}')
        L.append('END\n')
    return '\n'.join(L)

def main(src, out):
    pe = pefile.PE(src, fast_load=True)
    pe.parse_data_directories(directories=[pefile.DIRECTORY_ENTRY['IMAGE_DIRECTORY_ENTRY_RESOURCE']])
    os.makedirs(os.path.join(out, 'bitmaps'), exist_ok=True)
    res = {'dialogs': {}, 'menus': {}, 'strings': {}, 'accelerators': {}, 'toolbars': {}, 'bitmaps': []}
    for t in pe.DIRECTORY_ENTRY_RESOURCE.entries:
        for e in t.directory.entries:
            rid = str(e.name) if e.name else e.id
            lang = e.directory.entries[0]
            b = pe.get_data(lang.data.struct.OffsetToData, lang.data.struct.Size)
            if t.id == RT_DIALOG: res['dialogs'][rid] = parse_dialog(b)
            elif t.id == RT_MENU: res['menus'][rid] = parse_menu(b)
            elif t.id == RT_STRING: res['strings'].update(parse_strings(rid, b))
            elif t.id == RT_ACCEL: res['accelerators'][rid] = parse_accel(b)
            elif t.id == RT_TOOLBAR: res['toolbars'][rid] = parse_toolbar(b)
            elif t.id == RT_BITMAP:
                p = os.path.join(out, 'bitmaps', f'{rid}.png')
                try: bmp_to_png(b, p); res['bitmaps'].append(rid)
                except Exception as ex: print('bitmap', rid, ex)
    json.dump(res, open(os.path.join(out, 'resources.json'), 'w', encoding='utf-8'), indent=1, ensure_ascii=False)
    open(os.path.join(out, 'resources.rc'), 'w', encoding='utf-8').write(rc_text(res))
    print({k: len(v) for k, v in res.items()})

if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
