import sys, json, subprocess, re, glob, os
T="/home/claude/z/ZoomMultistompZDL-main__1_/ZoomMultistompZDL-main/build"
sys.path.insert(0,T)
import dump_zdl_descriptor as d
from pathlib import Path
files=sorted(set(glob.glob('/home/claude/z/*/**/*.ZDL',recursive=True)+glob.glob('/home/claude/z/*/**/*.zdl',recursive=True)))
out={}
bad=0
for f in files:
    try:
        r=subprocess.run([sys.executable,'-I',T+'/dump_zdl_descriptor.py',f],capture_output=True,text=True,timeout=20).stdout
    except Exception: bad+=1;continue
    m=re.search(r'audio:\s+Fx_([A-Z0-9]+)_(\S+)\n\s+\d+\s+param',r)
    selfm=re.search(r'\d+\s+self\s+(\S+)',r)
    am=re.findall(r'handler: Fx_([A-Z0-9]+)_',r)
    if not selfm: bad+=1;continue
    name=selfm.group(1); cat=am[0] if am else '?'
    params=re.findall(r'\d+\s+param\s+(\S+)\s+(\d+)\s+(\d+)',r)
    key=(cat,name)
    if key not in out: out[key]={'cat':cat,'name':name,'params':[(p,int(mx),int(df)) for p,mx,df in params],'files':[]}
    out[key]['files'].append(os.path.relpath(f,'/home/claude/z'))
print(len(files),'files',len(out),'unique',bad,'unparsed',file=sys.stderr)
json.dump([dict(v) for v in out.values()],open('/home/claude/scripts/catalog.json','w'),indent=0)
from collections import Counter
print(Counter(v['cat'] for v in out.values()))
