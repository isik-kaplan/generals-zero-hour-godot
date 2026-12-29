#!/usr/bin/env python3
# Computer players at 30 and 60 steps a second: the same matches by seed, compared after equal time in the game (zheWatchStep in gx/Godot/zhe_lab.cpp).
# usage: AGENT=<you> check-ai.py first last [minutes]     plays the seeds that have no result yet, then compares all of them.  -new forgets the old results
import sys,os,subprocess,re,statistics as st,glob
R=os.path.expanduser('~/zh-engine'); A=os.environ.get('AGENT','play'); O=R+'/out/ai'; os.makedirs(O,exist_ok=True)
a=[x for x in sys.argv[1:] if x!='-new']; first,last=int(a[0]),int(a[1]); minutes=float(a[2]) if len(a)>2 else 12
if '-new' in sys.argv:
    for f in glob.glob(O+'/*.log'): os.remove(f)
def ok(s,r):
    f=f'{O}/{s}-{r}.log'; return os.path.exists(f) and 'WATCH finished' in open(f,errors='replace').read()
def start(s,r):
    u=f'{R}/out/app-user-ai{r}'; os.makedirs(u,exist_ok=True)
    return subprocess.Popen([f'{R}/agents/{A}/app_test',f'{R}/run-full/',f'{R}/run-full/ZH_Generals/',u+'/','3000','match='+os.environ.get('MAP','Maps\\Twilight Flame.map')],stdout=open(f'{O}/{s}-{r}.log','w'),stderr=subprocess.DEVNULL,env=dict(os.environ,ZHE_STEPS=str(r),ZHE_WATCH=str(minutes),ZHE_SEED=str(s)))
for s in range(first,last+1):
    for p in [start(s,r) for r in (30,60) if not ok(s,r)]: p.wait()
def read(s,r):
    d={}
    for l in open(f'{O}/{s}-{r}.log',errors='replace'):
        q=l.split()
        if q[:1]!=['WATCH'] or len(q)<4: continue
        p=d.setdefault(q[2],{})
        if q[3]=='has':
            t=int(q[1]); p['side']=q[5]
            for k,v in zip(q[6::2],q[7::2]): p[(k,t)]=int(v)
        else: p[q[3]]=float(q[1])
    return d
seeds=[s for s in range(first,last+1) if ok(s,30) and ok(s,60)]; pairs=[]
for s in seeds:
    x,y=read(s,30),read(s,60)
    for p in x:
        assert x[p]['side']==y[p]['side'],(s,p); pairs.append((s,p,x[p],y[p]))
print(len(seeds),'matches,',len(pairs),'players, paired by seed and side')
def show(name,k):
    v=[(x[k],y[k]) for _,_,x,y in pairs if k in x and k in y]
    if len(v)<3: print(f'  {name:24} too few: {len(v)}'); return
    d=[b-a for a,b in v]; m=st.mean(d); e=st.stdev(d)/len(d)**.5; ma=st.mean(a for a,_ in v)
    print(f"  {name:24} {ma:9.1f} at 30 {st.mean(b for _,b in v):9.1f} at 60   {100*m/ma if ma else 0:+6.1f}% +-{100*e/ma if ma else 0:.1f}  {'SYSTEMATIC?' if abs(m)>2.5*e and abs(m)>.02*abs(ma) else 'chance'}  ({len(v)})")
for m in (2,4,8,12):
    if m<=minutes:
        print(f'after {m} minutes')
        for k in ('earned','spent','army','worth','buildings','built','lost','destroyed'): show(k,(k,m*60))
print('seconds until'); show('first hurts an enemy','hurts'); show('first storms a building','storms')
