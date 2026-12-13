import json,re
F=json.load(open('funcs.json'))
# bucket by 64KB band, print dominant markers
def tag(fn):
    t=set()
    for s in fn['strs']:
        if re.search(r'\.cpp|\.h\b',s) and re.search(r'(kernel|gui|painting|widgets|text|styles|itemviews|dialogs|graphicsview|image|tools|io|qt)',s,re.I): t.add('QTSRC')
        if re.match(r'Q[A-Z]',s): t.add('Qstr')
        if re.search(r'MMD|OctaMED|octamed|\.med|Instr|sample|Sample|block|Block|song|Song',s): t.add('MED')
        if re.search(r'VST|vst',s): t.add('VST')
        if re.search(r'mpg|MPEG|mp3|layer',s,re.I): t.add('MP3')
        if re.search(r'R6\d\d\d|runtime error|_CrtDbg|locale|msvcr|__based',s): t.add('CRT')
        if re.search(r'png|jpeg|JPEG|libpng|zlib|inflate|deflate|tiff|gif',s,re.I): t.add('IMG')
    for v in fn['vft']:
        if re.match(r'Q[A-Z]',v): t.add('Qvft')
        elif not v.startswith(('std','type_info','boost')): t.add('Cvft:'+v)
    return t
from collections import Counter,defaultdict
B=defaultdict(Counter); lines=Counter(); n=Counter()
for fn in F:
    a=int(fn['addr'],16); b=a>>16
    n[b]+=1; lines[b]+=fn['end']-fn['start']
    for t in tag(fn):
        B[b]['Cvft' if t.startswith('Cvft') else t]+=1
for b in sorted(n):
    print(f"{b<<16:08X} n={n[b]:5d} lines={lines[b]:6d} ", dict(B[b].most_common(6)))
