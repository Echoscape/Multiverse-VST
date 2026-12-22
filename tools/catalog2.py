import json,glob,struct,re,collections,os
zdl=json.load(open('/home/claude/scripts/catalog.json'))
CATMAP={'CMP':'DYN','DYN':'DYN','FLT':'FLT','GEQ':'EQ','PEQ':'EQ','DRV':'DRV','BASSDRV':'DRV','AMP':'AMP','DCAMP':'AMP','BASSAMP':'AMP','BASSPREAMP':'AMP','MOD':'MOD','SFX':'SFX','DLY':'DLY','REV':'REV','PDL':'PDL','ST':'SFX','?':'SFX'}
G2={'DYNAMICS':'DYN','FILTER':'FLT','DRIVE':'DRV','AMP':'AMP','CABINET':'CAB','MODULATION':'MOD','SFX':'SFX','DELAY':'DLY','REVERB':'REV','PEDAL':'PDL','BASS DRIVE':'DRV','BASS AMP':'AMP','EQ':'EQ','ACOUSTIC':'AMP','LOOPER':'DLY','RHYTHM':'SFX'}
GN={1:'DYN',2:'FLT',3:'DRV',4:'AMP',5:'CAB',6:'MOD',7:'SFX',8:'DLY',9:'REV',11:'PDL',20:'AMP',29:'AMP',30:'SFX',31:'DLY'}
lib={}
for e in zdl:
    c=CATMAP.get(e['cat'],'SFX')
    srcs=sorted({f.split('/')[0].split('-',1)[-1].replace('-main','').replace('_','') for f in e['files']})
    lib[(c,e['name'].upper())]={'name':e['name'],'cat':c,'zcat':e['cat'],'params':[{'n':p,'max':mx,'def':df} for p,mx,df in e['params'] if p not in('Tail',)],'tail':any(p=='Tail' for p,_,_ in e['params']),'src':'ZDL','from':srcs}
n2=0;skip=0
for f in glob.glob('/home/claude/z/**/*.ZD2',recursive=True)+glob.glob('/home/claude/z/**/*.zd2',recursive=True):
    d=open(f,'rb').read()
    if d[:4]!=b'ZDLF' or len(d)<130: skip+=1;continue
    grp=d[95]; name=d[100:111].split(b'\0')[0].decode('latin1').strip()
    gname=d[111:122].split(b'\0')[0].decode('latin1').strip()
    c=G2.get(gname.upper(),GN.get(grp,'SFX'))
    params=[]
    i=d.find(b'PRME')
    if i>=0:
        L=struct.unpack_from('<I',d,i+4)[0]
        txt=d[i+8:i+8+L].decode('latin1','replace')
        for m in re.finditer(r'"name"\s*:\s*"([^"]*)"\s*,\s*"explanation"\s*:\s*"([^"]*)"',txt):
            params.append({'n':m.group(1),'max':100,'def':50,'x':m.group(2)})
    if not name: skip+=1;continue
    k=(c,name.upper())
    if k in lib:
        # enrich descriptions
        ex={p['n'].upper():p.get('x') for p in params}
        for p in lib[k]['params']:
            if ex.get(p['n'].upper()): p['x']=ex[p['n'].upper()]
        continue
    lib[k]={'name':name,'cat':c,'zcat':gname,'params':params,'tail':False,'src':'ZD2','from':[f.split('/ZoomPedalFun-main/')[-1].split('/')[0]] if 'ZoomPedalFun' in f else ['zd2']}
    n2+=1
print(len(lib),'total; ZD2 new',n2,'skipped',skip)
print(collections.Counter(v['cat'] for v in lib.values()))
json.dump(list(lib.values()),open('/home/claude/scripts/library.json','w'),indent=0)
