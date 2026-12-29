#!/usr/bin/env python3
# Scenes for the rules of the game that normal battles never reach: every button of every unit and building of all twelve armies, every upgrade, every kind
# of thing made and destroyed, script commands, and what is written by hand below. Every step is played without a clock, a window or sound
# (match_test -battle with ZHE_LAB, next/gx/Godot/zhe_lab.cpp and zhe_scenes.inl) and compared with reference/scenes: EA's checksum and test-deep.inl's hashes.
# usage: AGENT=<you> test-scenes.py [part ...]    without parts: all, one after the other     SAVE=1 stores new references, LIST=1 names the parts
#   TIMES=2 plays each part again and compares the two     EXE=<match_test> another program     ONLY=<text> only the scenes with this in their name, not compared
#   ZHE_COMPARE=near or routes-more is passed on: then the program ends at the first difference between our code and EA's
import os,re,struct,subprocess,sys,time
R=os.path.expanduser('~/zh-engine'); A=os.environ.get('AGENT','next'); EXE=os.environ.get('EXE',f'{R}/agents/{A}/match_test'); REF=f'{R}/reference/scenes'; O=f'{R}/out/scenes-{A}'
MAP='Tournament City'
files={}
for p in ['run/ZH_Generals/INI.big','run/INIZH.big']: # the later one replaces files of the same name
    d=open(f'{R}/{p}','rb').read(); q=16
    for _ in range(struct.unpack('>I',d[8:12])[0]):
        o,s=struct.unpack('>II',d[q:q+8]); e=d.index(b'\0',q+8); files[d[q+8:e].decode('latin1').lower()]=d[o:o+s].decode('latin1'); q=e+1
def lines(t):
    for l in t.splitlines():
        l=l.split(';')[0].split('//')[0].strip()
        if l: yield l
objs={}; order=[]
for f,t in sorted(files.items()):
    if not f.startswith('data\\ini\\object\\'): continue
    cur=None
    for l in lines(t):
        m=re.match(r'(?:Object|ChildObject|ObjectReskin)\s+(\w+)',l)
        if m and not re.match(r'\w+\s*=',l): cur=m[1]; objs[cur]=[]; continue
        if cur: objs[cur].append(l)
def get(o,k):
    for l in objs.get(o,[]):
        m=re.match(k+r'\s*=\s*(.+)$',l,re.I)
        if m: return m[1].strip()
    return ''
sets={}; cur=None
for l in lines(files['data\\ini\\commandset.ini']):
    m=re.match(r'CommandSet\s+(\w+)$',l)
    if m: cur=sets.setdefault(m[1],[]); continue
    m=re.match(r'\d+\s*=\s*(\w+)',l)
    if m and cur is not None and m[1] not in cur: cur.append(m[1])
buttons={}; cur=None
for l in lines(files['data\\ini\\commandbutton.ini']):
    m=re.match(r'CommandButton\s+(\w+)$',l)
    if m: cur=buttons.setdefault(m[1],{}); continue
    m=re.match(r'(\w+)\s*=\s*(.+)$',l)
    if m and cur is not None: cur[m[1]]=m[2].strip()
upgrades=re.findall(r'(?m)^Upgrade\s+(\w+)',files['data\\ini\\upgrade.ini'])
ARMIES={'America':'America','China':'China','GLA':'GLA','AirForce':'AirF_America','Laser':'Lazr_America','SuperWeapon':'SupW_America','Tank':'Tank_China','Infantry':'Infa_China','Nuke':'Nuke_China','Toxin':'Chem_GLA','Demolition':'Demo_GLA','Stealth':'Slth_GLA'}
def kind(o): return get(o,'KindOf').upper().split()
def playable(prefix): return sorted(o for o in objs if re.match(prefix+r'[A-Z]',o) and get(o,'CommandSet') and 'PROJECTILE' not in kind(o) and not re.search('Hulk|Debris|CINE|HighDef|HiDef|Rubble|NoHole|NoSpawn',o))

parts={} # name -> [scene, seconds, lines]
def scene(part,name,seconds,text): parts.setdefault(part,[]).append((re.sub(r'\W+','_',name),seconds,[l.strip() for l in text.strip().split('\n') if l.strip()]))
POWER='put zp1 AmericaPowerPlant me -620 300 0\nput zp2 AmericaPowerPlant me -540 300 0\nput zp3 ChinaPowerPlant me -620 -300 0\nput zp4 ChinaPowerPlant me -540 -300 0\nput zp5 ChinaPowerPlant me -460 -300 0\n'
FOES='put ta AmericaTankCrusader foe 150 60 180 hold noattack\nput tb ChinaPowerPlant foe 260 -60 0 noattack\nput tc GLAInfantryRebel foe 130 -40 180 hold noattack\nput td AmericaWarFactory foe 260 130 0 noattack\nput te ChinaSupplyCenter foe 380 0 0 noattack\nput tf AmericaTankCrusader me 60 90 0 health=0.4 hold\nput tg AmericaVehicleHumvee none 100 -110 0\nput th AmericaCommandCenter foe 420 220 0 noattack\nput ti AmericaParticleCannonUplink foe 420 -220 0 noattack\nput tj ChinaInternetCenter foe 540 100 0 noattack\n'
skip={'STOP','SELL'}
for army,prefix in ARMIES.items():
    for o in playable(prefix):
        st=sets.get(get(o,'CommandSet'),[]); st=[b for b in st if b in buttons and not re.search(r'SELL|STOP',buttons[b].get('Command',''))]
        if not st: continue
        text=POWER+FOES+f'put a {o} me 0 0 0\n'; t=0.5
        for u in sorted({buttons[b].get('Upgrade') for b in st}-{None}): 
            pass
        need={u for l in objs[o] for m in [re.match(r'TriggeredBy\s*=\s*(.+)$',l)] if m for u in m[1].split() if u in upgrades}
        for u in sorted(need): text+=f'at 0.1 - research {u}\n' if not re.search('Drone$|Overlord|Helix.*(Bunker|Tower|Cannon)|BombTruck',u) else ''
        dozer=0
        for b in st:
            c=buttons[b].get('Command',''); wait=1.0
            if c=='DOZER_CONSTRUCT': text+=f'at {t:.1f} a press {b} {(dozer%4)*110-160} {-250+(dozer//4)*110}\n'; dozer+=1; wait=2.5
            elif c in('SPECIAL_POWER','FIRE_WEAPON','SPECIAL_POWER_CONSTRUCT','HIJACK_VEHICLE','CONVERT_TO_CARBOMB','SABOTAGE_BUILDING','COMBATDROP','GUARD','ATTACK_MOVE'): text+=f'at {t:.1f} a press {b} 200 20\n'; wait=8 if c.startswith('SPECIAL') else 5
            elif c in('NONE','') : continue
            else: text+=f'at {t:.1f} a press {b} 120 20\n'
            t+=wait
        scene('buttons-'+army,o,min(150,t+(18 if any(buttons[b].get('Command','').startswith('SPECIAL') for b in st) else 12)),text+f'at {t:.1f} a say MSG_DO_STOP\nat {t+1:.1f} a say MSG_SELL')
    # everything the army has, every upgrade one after the other, then it is shot at and dies
    all_=[o for o in playable(prefix)]; text=''; n=0
    for o in all_:
        text+=f'put u{n} {o} me {(n%12)*110-600} {(n//12)*130-300} 0 hold\n'; n+=1
    mine=sorted({u for o in all_ for l in objs[o] for m in [re.match(r'(?:TriggeredBy|ConflictsWith)\s*=\s*(.+)$',l)] if m for u in m[1].split() if u in upgrades})
    t=1.0
    for u in mine: text+=f'at {t:.1f} - research {u}\nat {t+0.2:.1f} - each upgrade {u}\n'; t+=0.5
    for i in range(1,4): text+=''.join(f'at {t+i:.1f} u{k} vet {i}\n' for k in range(n))
    t+=5
    for k in ['EXPLOSION','FLAME','POISON','RADIATION','LASER','MICROWAVE','SNIPER','HACK','SMALL_ARMS','CRUSH','DISARM','KILL_PILOT','SURRENDER','UNRESISTABLE']: text+=f'at {t:.1f} - each hurt {k} 60\n'; t+=0.7
    scene('upgrades',army,t+25,text+f'at {t+8:.1f} - each kill')
# every kind of thing in the game's own list, alone and destroyed
KINDS=['EXPLOSION','FLAME','CRUSH','ARMOR_PIERCING','POISON','HEALING','SMALL_ARMS','WATER','PENALTY','FALLING','TOPPLING','SUBDUAL_MISSILE','SUBDUAL_VEHICLE','STATUS']
N=0
for t in files:
    if t.startswith('data\\ini\\object\\') or t=='data\\ini\\crate.ini' or t=='data\\ini\\default\\object.ini': N+=len(re.findall(r'(?m)^\s*(?:Object|ChildObject|ObjectReskin)\s+\w+',files[t]))
for i in range(0,N+32,32):
    k=(i//32)%len(KINDS); scene(f'things-{1+i//(N//4+32)}',f'things_{i}',13,f'at 0 - things {i} 32 {"me" if (i//32)%3 else "none"}\nat 4 - each hurt {KINDS[k]} 40\nat 5 - each hurt {KINDS[(k+5)%len(KINDS)]} 400\nat 7 - each kill')
exec(open(f'{R}/test-scenes-hand.py').read())

if os.environ.get('LIST'): print('\n'.join(f'{p}: {len(s)} scenes, {sum(x[1] for x in s):.0f} s of the game' for p,s in parts.items())); sys.exit()
def play(part,again=''):
    os.makedirs(f'{O}/u{part}',exist_ok=True); os.makedirs(REF,exist_ok=True); lab=f'{O}/{part}.lab'; log=f'{O}/{part}{again}.log'; only=os.environ.get('ONLY')
    where=setup.get(part,{})
    with open(lab,'w') as f:
        for n,s,l in parts[part]:
            if not only or only in n: f.write(f'scene {n} {s:g} 1\n'+'\n'.join(l)+'\n')
    e=dict(os.environ,ZHE_LAB=lab,ZHE_ARMIES=where.get('armies','America,GLA'),ZHE_DEEP=where.get('deep','50')); t=time.time()
    with open(log,'w') as f: code=subprocess.run(['nice','-n','19',EXE,'-battle',f'{R}/run/',f'{R}/run/ZH_Generals/',f'{O}/u{part}/','-aiMatch',f'Maps\\{where.get("map",MAP)}.map','-aiMatchSeed','1','-aiMatchFrames','9000000','-aiMatchPlayers','2'],stdout=f,stderr=open(log+'.err','w'),cwd=R+'/run',env=e).returncode
    out=[]; now='start'; last=''; refused=0
    for l in open(log,errors='replace'):
        if l.startswith('LAB scene'): now=l.split()[2]; out.append('scene '+now)
        elif re.match(r'(frame|deep)=',l): out.append(l.rstrip())
        elif 'REFUSED' in l or l.startswith(('LAB nothing','LAB no ','LAB cannot')): refused+=1
        last=l
    ok=code==0 and last.startswith('LAB finished'); return ok,out,now,last.strip(),code,refused,time.time()-t
def differ(a,b):
    now='start'
    for x,y in zip(a,b):
        if x!=y:
            if x.startswith('deep=') and y.startswith('deep='):
                s=[p.split('=')[0] for p,q in zip(x.split(),y.split()) if p!=q and not p.startswith('all=')]; return f'scene {now}, {x.split()[0]}: {", ".join(s)}'
            return f'scene {now}: {x[:60]} / {y[:60]}'
        if x.startswith('scene '): now=x[6:]
    return f'{len(a)} and {len(b)} lines'
bad=0
for part in sys.argv[1:] or list(parts):
    if part not in parts: print('no part',part); bad=1; continue
    ok,out,now,last,code,refused,took=play(part); n=len(parts[part]); f=f'{REF}/{part}.txt'; text='\n'.join(out)+'\n'
    if not ok: bad=1; print(f'{part}: STOPPED in scene {now}, exit {code}: {last[:160]}'); continue
    if os.environ.get('ONLY'): print(f'{part}: played, {refused} orders refused, log {O}/{part}.log'); continue
    if os.environ.get('TIMES'):
        ok2,out2,*_=play(part,'-again')
        if out2!=out: bad=1; print(f'{part}: DIFFERENT the second time, {differ(out,out2)}'); continue
    if os.environ.get('SAVE'): open(f,'w').write(text); print(f'{part}: saved, {n} scenes, {sum(l.startswith("deep=") for l in out)} hashes, {refused} orders refused, {took:.0f} s')
    elif not os.path.exists(f): bad=1; print(f'{part}: no reference')
    elif open(f).read()==text: print(f'{part}: same, {n} scenes, {sum(l.startswith("deep=") for l in out)} hashes, {took:.0f} s')
    else: bad=1; print(f'{part}: DIFFERENT, {differ(open(f).read().split(chr(10)),text.split(chr(10)))}')
    sys.stdout.flush()
print('FAILED' if bad else 'PASS'); sys.exit(bad)
