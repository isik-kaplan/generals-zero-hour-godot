#!/usr/bin/env python3
# Compares the numbers in the player's own files, read here without the engine, with those the running game holds.
# usage: check-stats.py list > names ; ZHE_STATS=names app_test ... > log ; check-stats.py compare log
import struct,re,sys,math,os
R=os.path.expanduser('~/zh-engine/run-full/')
files={}
for p in ['ZH_Generals/INI.big','INIZH.big']: # the later one replaces files of the same name
    f=open(R+p,'rb'); n=struct.unpack('>I',f.read(16)[8:12])[0]
    for _ in range(n):
        o,s=struct.unpack('>II',f.read(8)); nm=b''
        while (c:=f.read(1))!=b'\0': nm+=c
        q=f.tell(); f.seek(o); files[nm.decode('latin1').lower()]=f.read(s).decode('latin1'); f.seek(q)
def lines(t):
    for l in t.splitlines():
        l=l.split(';')[0].split('//')[0].strip()
        if l: yield l
defs={}
for t in files.values():
    for l in lines(t):
        m=re.match(r'#define\s+(\S+)\s+(\S+)$',l)
        if m: defs[m[1]]=m[2]
def num(v):
    v=defs.get(v,v)
    try: return float(v.rstrip('%fF'))
    except ValueError: return None
def frames(ms,rate): return math.ceil(round(ms*rate/1000,3))
W={'PrimaryDamage','PrimaryDamageRadius','SecondaryDamage','SecondaryDamageRadius','AttackRange','MinimumAttackRange','ScatterRadius','ScatterRadiusVsInfantry','ShockWaveAmount','ShockWaveRadius','ClipSize','ContinuousFireOne','ContinuousFireTwo'}
want={} # key -> value, key: kind name field
skipped=[]
def put(k,v):
    if v is None: skipped.append(k)
    else: want[k]=v
cur=None
for l in lines(files['data\\ini\\weapon.ini']):
    m=re.match(r'Weapon\s+(\S+)$',l)
    if m: cur=m[1]; continue
    if l.lower()=='end': cur=None; continue
    m=re.match(r'(\w+)\s*=\s*(.+)$',l)
    if not m or not cur: continue
    k,v=m[1],m[2].strip()
    if k in W: put(('W',cur,k),num(v.split()[0]))
    elif k=='DamageType': want[('W',cur,k)]=v.upper()
    elif k in('ClipReloadTime','PreAttackDelay'):
        x=num(v.split()[0])
        for r in (30,60): put(('W',cur,k+str(r)),None if x is None else frames(x,r))
    elif k=='DelayBetweenShots':
        mm=re.match(r'Min\s*:\s*(\S+)\s+Max\s*:\s*(\S+)',v,re.I); a=num(mm[1] if mm else v.split()[0]); b=num(mm[2]) if mm else a
        for r in (30,60):
            put(('W',cur,'DelayMin%d'%r),None if a is None else frames(a,r)); put(('W',cur,'DelayMax%d'%r),None if b is None else frames(b,r))
    elif k=='WeaponSpeed':
        x=num(v.split()[0])
        for r in (30,60): put(('W',cur,k+str(r)),None if x is None else x/r)
cur=None
types=set(v for k,v in want.items() if k[2]=='DamageType')
for l in lines(files['data\\ini\\armor.ini']):
    m=re.match(r'Armor\s+(?!=)(\S+)$',l)
    if m: cur=m[1]; continue
    if l.lower()=='end': cur=None; continue
    m=re.match(r'Armor\s*=\s*(\S+)\s+(\S+)',l)
    if m and cur:
        x=num(m[2]); x=None if x is None else x/100
        if m[1].lower()=='default':
            for t in types: put(('A',cur,t),x)
        else: put(('A',cur,m[1].upper()),x)
cur=None
for l in lines(files['data\\ini\\locomotor.ini']):
    m=re.match(r'Locomotor\s+(\S+)$',l)
    if m: cur=m[1]; continue
    if l.lower()=='end': cur=None; continue
    m=re.match(r'(Speed|SpeedDamaged|Acceleration|Braking|TurnRate)\s*=\s*(\S+)',l)
    if m and cur:
        x=num(m[2]); p=2 if m[1] in('Acceleration','Braking') else 1
        for r in (30,60): put(('L',cur,m[1]+str(r)),None if x is None else (math.radians(x) if m[1]=='TurnRate' else x)/r**p)
for f,t in sorted(files.items()):
    if not f.startswith('data\\ini\\object\\'): continue
    cur=None; body=False
    for l in lines(t):
        m=re.match(r'(?:Object|ChildObject|ObjectReskin)\s+(\w+)(\s+\w+)?$',l)
        if m: cur=m[1]; body=False; continue
        if not cur: continue
        if re.match(r'Body\s*=',l): body=not re.search(r'InactiveBody|HighlanderBody\b',l); continue
        if body and l.lower()=='end': body=False
        m=re.match(r'(BuildCost|BuildTime|VisionRange|ShroudClearingRange|MaxHealth|InitialHealth)\s*=\s*(\S+)',l)
        if m and (body or 'Health' not in m[1]): put(('T',cur,m[1]),num(m[2]))
if sys.argv[1]=='list':
    for k,n in sorted(set((k[0],k[1]) for k in want)): print(k,n)
else:
    got={}
    for l in open(sys.argv[2],errors='replace'):
        if l.startswith('STAT '):
            _,k,n,f,v=l.split(None,4); got[(k,n,f)]=v.strip()
    bad=[];miss=[];per={}
    for k,v in want.items():
        g=got.get(k)
        if g is None: miss.append(k); continue
        ok=g.upper()==v if isinstance(v,str) else abs(float(g)-v)<=max(1e-3*abs(v),1e-5)
        c=per.setdefault(k[0],[0,0,set()]); c[ok is False]+=1; c[2].add(k[1])
        if not ok: bad.append((k,v,g))
    for k,c in per.items(): print({'W':'weapons','A':'armors','L':'movement types','T':'units and buildings'}[k],len(c[2]),'- numbers the same',c[0],'- different',c[1])
    print('not reported by the game',len(miss),miss[:6]); print('not readable here',len(skipped),skipped[:6])
    for b in bad[:40]: print('DIFFERENT %s: file %s, game %s'%(' '.join(b[0]),b[1],b[2]))
