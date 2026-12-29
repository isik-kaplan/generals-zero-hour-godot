#!/usr/bin/env python3
# Rate of fire of every weapon that a unit or building aims, at 30 and 60 steps a second (gx/Godot/zhe_lab.cpp).
# usage: AGENT=<you> check-fire.py
import os,re,subprocess,sys
R=os.path.expanduser('~/zh-engine'); A=os.environ.get('AGENT','play')
sys.argv=['check-stats.py','list']; keep=sys.stdout; sys.stdout=open(os.devnull,'w'); exec(open(R+'/check-stats.py').read()); sys.stdout=keep
R=os.path.expanduser('~/zh-engine'); weapon={}; cur=None
for l in lines(files['data\\ini\\weapon.ini']):
    m=re.match(r'Weapon\s+(\w+)$',l)
    if m: cur=weapon.setdefault(m[1],{}); continue
    m=re.match(r'(\w+)\s*=\s*(.+)$',l)
    if m and cur is not None: cur.setdefault(m[1],m[2])
use={} # weapon -> [(object, conditions, slot)]
for f,t in sorted(files.items()):
    if not f.startswith('data\\ini\\object\\'): continue
    obj=None; ws=False
    for l in lines(t):
        m=re.match(r'(?:Object|ChildObject|ObjectReskin)\s+(\w+)(\s+\w+)?$',l)
        if m: obj=m[1]; continue
        if l=='WeaponSet': ws=True; cond=[]; continue
        if ws and l.lower()=='end': ws=False
        if not ws: continue
        m=re.match(r'Conditions\s*=?\s*(.+)$',l)
        if m: cond=[c for c in m[1].split() if c.upper()!='NONE']
        m=re.match(r'Weapon\s*=\s*(PRIMARY|SECONDARY|TERTIARY)\s+(\w+)',l)
        if m and m[2] in weapon: use.setdefault(m[2],[]).append((obj,cond,{'PRIMARY':0,'SECONDARY':1,'TERTIARY':2}[m[1]]))
# weapons that need something special: name, seconds, scene, weapons that count from the first shot on
P='put p1 AmericaPowerPlant me -450 230 0\nput p2 AmericaPowerPlant me -380 230 0\nput p3 AmericaPowerPlant me -310 230 0\n'
BM='ChinaTankBattleMaster'
extra=[]
def ex(secs,text): extra.append((secs,text))
for o in ('','Lazr_','SupW_'):
    for d,b in ((180,BM+' foe'),(200,'AmericaVehicleComanche foe')): ex(60,P+f'put a {o}AmericaPatriotBattery me 0 0 0\nput c {o}AmericaPatriotBattery me -120 60 0\nput b {b} {d} 0 180 noattack hold endless')
for j,f in (('AmericaJetAurora','Airfield'),('SupW_AmericaJetAurora','Airfield'),('AmericaJetStealthFighter','Airfield'),('ChinaJetMIG','China'),('ChinaJetMIG ws=PLAYER_UPGRADE','China'),('Nuke_ChinaJetMIG','China'),('Nuke_ChinaJetMIG ws=PLAYER_UPGRADE','China')):
    n,_,w=j.partition(' '); field='ChinaAirfield' if f=='China' else 'AmericaAirfield'
    ex(120,P+f'put f {field} me -350 0 0\nput s AmericaStrategyCenter me -350 -200 0\nput b {BM} foe 350 0 180 noattack hold endless\nat 0.1 a science SCIENCE_StealthFighter\nat 0.5 f spawn {n} {w}\n'+'\n'.join(f'at {t} {n} attack b' for t in (8,40,75)))
for w in ('CRATEUPGRADE_ONE','CRATEUPGRADE_TWO','PLAYER_UPGRADE','CRATEUPGRADE_ONE ws=PLAYER_UPGRADE','CRATEUPGRADE_TWO ws=PLAYER_UPGRADE'):
    for o in ('','Chem_'): ex(30,f'put a {o}GLAVehicleToxinTruck me 0 0 0 ws={w} slot=1\nput b {BM} foe 12 0 180 noattack hold endless\nat 0.5 a ground 12 0')
ex(100,f'put a GLAInfantryJarmenKell me 0 0 0 slot=1\nput b {BM} foe 150 0 180 noattack hold endless\nat 0.5 a attack b')
ex(100,f'put a GLAInfantryJarmenKell me 0 0 0 slot=1\nput b AmericaVehicleHumvee foe 150 0 180 noattack hold\nput c {BM} foe 150 40 180 noattack hold\nput d {BM} foe 150 -40 180 noattack hold\nat 0.5 a attack b\nat 33 a attack c\nat 66 a attack d')
ex(90,'put a AmericaVehicleComanche me 0 0 0 ws=PLAYER_UPGRADE slot=2\nput b ChinaPowerPlant foe 150 0 180 noattack hold endless\nat 0.5 a ground 150 0')
ex(60,'put a GLAInfantryAngryMobNexus me 0 0 0\nput b '+BM+' foe 60 0 180 noattack hold endless\nat 0.5 a attack b')
ex(60,'at 0.1 a research Upgrade_GLAArmTheMob\nput a GLAInfantryAngryMobNexus me 0 0 0\nput b '+BM+' foe 60 0 180 noattack hold endless\nat 3 a attack b')
ex(30,'put a Chem_GLAVehicleCombatBike me 0 0 0 ws=WEAPON_RIDER3 slot=0\nput b '+BM+' foe 120 0 180 noattack hold endless\nat 0.5 a attack b')
for o in ('GLAInfantryTerrorist','CarScrapSuicide','ConvoyTruckArmedWithNuke','CINE_ConvoyNuke','Demo_GLAInfantryRebel ws=PLAYER_UPGRADE slot=2'): ex(20,f'put a {o} me 0 0 0\nput b {BM} foe 80 0 180 noattack hold endless\nat 0.5 a attack b')
for o in ('AmericaVehicleDozer','GLAInfantryWorker'): ex(60,f'put a {o} me 0 0 0 ws=MINE_CLEARING_DETAIL slot=0\n'+'\n'.join(f'put m{i} ChinaStandardMine foe {40+i*20} 0 0' for i in range(4))+'\n'+'\n'.join(f'at {0.5+i*14} a attack m{i}' for i in range(4)))
ex(90,P+'put a AmericaStrategyCenter me 0 0 0\nput b ChinaPowerPlant foe 300 0 180 noattack endless\nat 0.5 a button Command_InitiateBattlePlanBombardment\nat 20 a attack b')
ex(60,P+'put o AmericaCommandCenter me -200 0 0\nput b ChinaPowerPlant foe 200 0 180 noattack endless\nat 1 o power SuperweaponSpectreGunship 200 0')
def play(lab,n):
    ps=[]
    for r in (30,60):
        u=f'{R}/out/app-user-play-fire{r}'; os.makedirs(u,exist_ok=True)
        ps.append(subprocess.Popen([f'{R}/agents/{A}/app_test',f'{R}/run-full/',f'{R}/run-full/ZH_Generals/',u+'/','3000','match=Maps\\Twilight Flame.map'],stdout=open(f'{R}/out/play-fire{n}-{r}.log','w'),stderr=subprocess.DEVNULL,env=dict(os.environ,ZHE_STEPS=str(r),ZHE_LAB=lab)))
    for p in ps: p.wait()
def run(todo,target,n,how='attack b',lock=True):
    lab=f'{R}/out/play-fire{n}.lab'
    with open(lab,'w') as f:
        for i,(w,(o,c,s)) in enumerate(todo):
            far=num(weapon[w].get('AttackRange','100').split()[0]) or 100; near=num(weapon[w].get('MinimumAttackRange','0').split()[0]) or 0
            d=min(max(near+20,min((near+far)/2,far*.7)),500)
            f.write(f"scene s{i} 45 1\nput a {o} me {-d/2} 0 0 endless {'slot=%d'%s if lock else ''} {' '.join('ws='+x.upper() for x in c)}\nput b {target} foe {d/2} 0 180 noattack hold endless\nat 0.5 a {how.replace('X',str(d/2))}\n")
    play(lab,n)
    res={}
    for r in (30,60):
        done=False
        for l in open(f'{R}/out/play-fire{n}-{r}.log',errors='replace'):
            q=l.split()
            if q[:2]==['LAB','scene']: i=int(q[2][1:])
            elif q[:2]==['LAB','finished']: done=True
            elif q[:2]==['LAB','E'] and q[3]=='shot' and q[4]=='a' and len(q)>5 and q[5]==todo[i][0]: res.setdefault(todo[i][0],{30:[],60:[]})[r].append(float(q[2]))
        if not done: print('NOT FINISHED',n,r)
    return res
got={}
n=0
for k in (0,1): # another carrier when the first one does not fire
    for target in ('ChinaTankBattleMaster','GLAInfantryRebel','AmericaVehicleComanche'):
        todo=[(w,u[min(k,len(u)-1)]) for w,u in sorted(use.items()) if w not in got and (k==0 or len(u)>1)]
        if todo:
            n+=1
            for w,r in run(todo,target,n).items():
                if len(r[30])>2 or len(r[60])>2: got[w]=r
for how,lock,target in (('ground X 0',True,'ChinaTankBattleMaster'),('attack b',False,'ChinaTankBattleMaster'),('attack b',False,'AmericaVehicleComanche'),('attack b',True,'ChinaPowerPlant'),('ground X 0',False,'ChinaPowerPlant')):
    todo=[(w,u[0]) for w,u in sorted(use.items()) if w not in got]; n+=1
    for w,r in run(todo,target,n,how,lock).items():
        if len(r[30])>2 or len(r[60])>2: got[w]=r
lab=f'{R}/out/play-fireX.lab'; open(lab,'w').write(''.join(f'scene x{i} {t} 1\n'+x.replace('\\n','\n')+'\n' for i,(t,x) in enumerate(extra))); play(lab,'X')
special={}
for r in (30,60):
    k=None
    for l in open(f'{R}/out/play-fireX-{r}.log',errors='replace'):
        q=l.split()
        if q[:2]==['LAB','scene']: k=q[2]
        elif q[:2]==['LAB','E'] and q[3]=='shot' and len(q)>5 and q[5] not in got: special.setdefault((q[5],k),{30:{},60:{}})[r].setdefault(q[4],[]).append(float(q[2]))
best={}
for (w,k),v in special.items():
    m=sum(len(t) for t in v[30].values())+sum(len(t) for t in v[60].values())
    if m>best.get(w,(0,))[0]: best[w]=(m,k,v)
print(len(weapon),'weapons,',len(use),'aimed by a unit or building,',len(got),'fired more than twice')
bad=0
for w,r in sorted(got.items()):
    m=min(len(r[30]),len(r[60]))
    if m<3: print('  DIFFERENT',w,'shots',len(r[30]),len(r[60])); bad+=1; continue
    a,b=[(r[x][m-1]-r[x][0])/(m-1) for x in (30,60)]
    if abs(a/b-1)>.01 or abs(r[30][0]-r[60][0])>.15: bad+=1; print(f'  DIFFERENT {w} ({use[w][0][0]}): every {a:.3f} s at 30, {b:.3f} s at 60 ({100*(a/b-1):+.1f}%), first {r[30][0]:.2f} {r[60][0]:.2f}, shots {len(r[30])} {len(r[60])}, delay {weapon[w].get("DelayBetweenShots")}')
print('special scenes:')
for w,(m,k,v) in sorted(best.items()):
    n={r:sum(len(t) for t in v[r].values()) for r in v}; f={r:min((t[0] for t in v[r].values()),default=0) for r in v}
    gaps={r:sorted(b-a for t in v[r].values() for a,b in zip(t,t[1:])) for r in v}; mid={r:gaps[r][len(gaps[r])//2] if gaps[r] else 0 for r in v}
    off=abs(n[30]-n[60])>max(1,.03*n[30]) or abs(f[30]-f[60])>.15 or abs(mid[30]-mid[60])>max(.02,.01*mid[30]); bad+=off
    print(f"  {'DIFFERENT' if off else 'same     '} {w} [{k}]: shots {n[30]} {n[60]}, first {f[30]:.2f} {f[60]:.2f}, usual gap {mid[30]:.3f} {mid[60]:.3f}")
print(bad,'differ')
print('did not fire here:',*[w for w in sorted(use) if w not in got and w not in best])
print('aimed by nothing:',len(set(weapon)-set(use)))
