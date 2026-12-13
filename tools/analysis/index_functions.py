import re,sys,json
src=sys.argv[1]; out=sys.argv[2]
hdr=re.compile(r'^//----- \(([0-9A-F]+)\)')
strre=re.compile(r'"((?:[^"\\]|\\.){3,})"')
vre=re.compile(r'([A-Za-z0-9_:]+)::`vftable')
callre=re.compile(r'\b(sub_[0-9A-F]+|[A-Za-z_][A-Za-z0-9_]*)\(')
funcs=[];cur=None
with open(src,encoding='latin-1') as f:
    for ln,line in enumerate(f,1):
        m=hdr.match(line)
        if m:
            if cur: cur['end']=ln-1; funcs.append(cur)
            cur={'addr':m.group(1),'start':ln,'strs':set(),'vft':set(),'calls':set(),'sig':None}
            continue
        if cur is None: continue
        if cur['sig'] is None and line.strip() and not line.startswith('//'):
            cur['sig']=line.strip()
        for s in strre.findall(line): cur['strs'].add(s[:80])
        for v in vre.findall(line): cur['vft'].add(v)
        for c in callre.findall(line):
            if c.startswith('sub_') or c[0].isupper() or c.startswith('_'): cur['calls'].add(c)
    if cur: cur['end']=ln; funcs.append(cur)
for fn in funcs:
    for k in ('strs','vft','calls'): fn[k]=sorted(fn[k])
json.dump(funcs,open(out,'w'))
print(len(funcs))
