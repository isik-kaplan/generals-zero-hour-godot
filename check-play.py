#!/usr/bin/env python3
# Plays small scenes at 30 and 60 steps a second (gx/Godot/zhe_lab.cpp) and compares when, how often and how much, in seconds of the game.
# usage: AGENT=<you> check-play.py [group or part of a scene name...] [-n repeats] [-v]    (-v: all numbers, not only the different ones)
import sys,os,subprocess,re,statistics as st
R=os.path.expanduser('~/zh-engine'); A=os.environ.get('AGENT','play')
scenes=[] # group, name, seconds, repeats or None, lines
def scene(group,name,seconds,text,repeats=None): scenes.append((group,name,seconds,repeats,[l.strip() for l in text.strip().split('\n')]))
def duel(a,b,dist=150,secs=30,opt='',opt2='',verb='attack',extra='',tag='',group='duel',bx=100):
    scene(group,'%s>%s%s'%(a,b,tag),secs,f'put a {a} me {bx-dist} 0 0 {opt} track\nput b {b} foe {bx} 0 180 noattack {opt2}\n{extra}\nat 0.5 a {verb} b')
ON='put p1 AmericaPowerPlant me -450 230 0\nput p2 AmericaPowerPlant me -380 230 0\nput p3 ChinaPowerPlant me -450 -230 0\nput p4 ChinaPowerPlant me -380 -230 0' # base defences do nothing without power
BM='ChinaTankBattleMaster'; RG='GLAInfantryRebel'; BD='ChinaPowerPlant'
for a in ['AmericaTankCrusader','AmericaTankPaladin','AmericaTankMicrowave','ChinaTankBattleMaster','ChinaTankOverlord','ChinaTankDragon','GLATankScorpion','GLATankMarauder','AmericaVehicleHumvee','GLAVehicleTechnical','GLAVehicleRocketBuggy','GLAVehicleCombatBike','GLAVehicleToxinTruck','ChinaTankGattling','GLAVehicleQuadCannon','AmericaTankAvenger','AmericaVehicleComanche','ChinaVehicleHelix','AmericaInfantryMissileDefender','ChinaInfantryTankHunter','GLAInfantryTunnelDefender','GLAInfantryTerrorist']:
    duel(a,BM,250,30)
for a in ['AmericaInfantryRanger','ChinaInfantryRedguard','GLAInfantryRebel','AmericaInfantryColonelBurton','GLAInfantryJarmenKell','AmericaInfantryPathfinder','ChinaTankGattling','GLAVehicleQuadCannon','GLAVehicleToxinTruck','ChinaTankDragon','AmericaTankCrusader','AmericaVehicleHumvee']:
    duel(a,RG,250,20,tag=':i')
for a in ['AmericaVehicleTomahawk','ChinaVehicleInfernoCannon','ChinaVehicleNukeLauncher','GLAVehicleScudLauncher']: duel(a,BD,320,45,tag=':b')
for a in ['AmericaPatriotBattery','ChinaGattlingCannon','GLAStingerSite','AmericaFireBase']: duel(a,BM,150,25,extra=ON,group='defence')
for a,s in [('AmericaPatriotBattery',''),('ChinaGattlingCannon',''),('GLAStingerSite',''),('AmericaTankAvenger','')]: duel(a,'AmericaVehicleComanche',150,25,extra=ON,tag=':air',group='defence')
for v in (1,2,3): duel('AmericaTankCrusader',BM,150,25,'vet=%d'%v,tag=':vet%d'%v,group='bonus'); duel(BM,'AmericaTankCrusader',150,25,'','vet=%d'%v,tag=':tvet%d'%v,group='bonus')
for a,u in [(BM,'Upgrade_ChinaUraniumShells'),('ChinaTankGattling','Upgrade_ChinaChainGuns'),('GLATankScorpion','Upgrade_GLAScorpionRocket'),('GLAVehicleTechnical','Upgrade_GLAAPBullets'),('GLAVehicleRocketBuggy','Upgrade_GLAAPRockets'),('AmericaVehicleHumvee','Upgrade_AmericaTOWMissile'),('AmericaInfantryMissileDefender','Upgrade_AmericaLaserMissiles')]:
    duel(a,'AmericaTankCrusader',150,30,extra='at 0 a research '+u,tag=':'+u.split('_')[1],group='bonus')
scene('bonus','horde redguards',20,'\n'.join('put r%d ChinaInfantryRedguard me %d %d 0'%(i,-20-(i//4)*10,(i%4)*10-15) for i in range(8))+'\nput b ChinaTankBattleMaster foe 60 0 180 noattack\n'+'\n'.join('at 0.5 r%d attack b'%i for i in range(8)))
duel('GLAInfantryAngryMobNexus',BM,200,40,tag=':mob',group='bonus'); duel('AmericaVehicleTomahawk',RG,250,20,tag=':thrown',group='bonus')
scene('bonus','mob walks',30,'put a GLAInfantryAngryMobNexus me -250 0 0 track\nat 3 a move 250 0')
# damage that goes on, healing, repairing
scene('health','toxin truck on the ground',25,'put a GLAVehicleToxinTruck me -60 0 0\nput b AmericaTankCrusader foe 0 0 0 noattack hold\nput c AmericaInfantryRanger foe 10 20 0 noattack hold\nat 0.5 a ground 0 0\nat 6 a stop')
scene('health','inferno fire',30,'put a ChinaVehicleInfernoCannon me -220 0 0\nput b AmericaTankCrusader foe 0 0 0 noattack hold\nput c AmericaInfantryRanger foe 12 20 0 noattack hold\nat 0.5 a ground 0 0')
scene('health','veteran heals itself',60,'put a AmericaTankCrusader me 0 0 0 vet=3 health=0.4',1)
scene('health','ambulance',40,'put a AmericaVehicleMedic me 0 0 0\nput b AmericaInfantryRanger me 20 10 0 health=0.3\nput c AmericaTankCrusader me 30 -20 0 health=0.3',1)
scene('health','propaganda',60,'put a ChinaSpeakerTower me 0 0 0\nput b ChinaTankBattleMaster me 50 10 0 health=0.3\nput c ChinaInfantryRedguard me 40 -20 0 health=0.3',1)
scene('health','repair at factory',60,'put a AmericaWarFactory me 0 0 0\nput p AmericaPowerPlant me 0 250 0\nput b AmericaTankCrusader me 200 100 0 health=0.3 track\nat 0.5 b getrepaired a',2)
scene('health','barracks heals',40,'put a AmericaBarracks me 0 0 0\nput b AmericaInfantryRanger me 150 100 0 health=0.3 track\nat 0.5 b gethealed a',2)
scene('health','dozer repairs',60,'put a AmericaPowerPlant me 0 0 0 health=0.5\nput d AmericaVehicleDozer me 150 0 180 track\nat 0.5 d repair a',2)
scene('health','GLA junk repair',60,'put a GLATankScorpion me 0 0 0 health=0.4\nat 0 a research Upgrade_GLAJunkRepair',1)
scene('health','repair drone',60,'put a AmericaTankCrusader me 0 0 0 health=0.4 up=Upgrade_AmericaBattleDrone',2)
scene('health','tech hospital',40,'put a TechHospital me 0 0 0\nput c AmericaInfantryRanger me 200 0 0 health=0.3',1)
# making and earning
P='put p AmericaPowerPlant me -400 200 0\nput q AmericaPowerPlant me -300 200 0\n'
C='put p ChinaPowerPlant me -400 200 0\nput q ChinaPowerPlant me -300 200 0\n'
for f,us in [('AmericaWarFactory',['AmericaTankCrusader','AmericaVehicleHumvee']),('AmericaBarracks',['AmericaInfantryRanger','AmericaInfantryMissileDefender']),('ChinaWarFactory',['ChinaTankOverlord']),('ChinaBarracks',['ChinaInfantryRedguard','ChinaInfantryHacker']),('GLAArmsDealer',['GLATankScorpion']),('AmericaAirfield',['AmericaJetRaptor','AmericaVehicleComanche'])]:
    for u in us: scene('make',f'{f} {u}',70,P+C.replace('put p','put r').replace('put q','put s').replace('200 0','-250 0')+f'put f {f} me 0 0 0\nat 0.5 f train {u}\nat 0.5 f train {u}',1)
scene('make','upgrade',75,P+'put f AmericaBarracks me 0 0 0\nat 0.5 f upgrade Upgrade_AmericaRangerFlashBangGrenade',1)
scene('make','without power',90,'put f AmericaWarFactory me 0 0 0\nat 0.5 f train AmericaTankCrusader',1)
for d,b in [('AmericaVehicleDozer','AmericaPowerPlant'),('AmericaVehicleDozer','AmericaBarracks'),('ChinaVehicleDozer','ChinaPowerPlant'),('GLAInfantryWorker','GLABarracks')]: scene('make',f'{d} {b}',70,f'put d {d} me -150 0 0\nat 0.5 d build {b} 0 0',1)
scene('make','sell',20,'put f AmericaBarracks me 0 0 0\nat 0.5 f sell',1)
scene('money','chinook',120,'put s AmericaSupplyCenter me -200 0 0\nput w SupplyWarehouse none 200 0 0\nput t AmericaVehicleChinook me -100 0 0\nat 0.5 t dock w',2)
scene('money','supply truck',120,'put s ChinaSupplyCenter me -200 0 0\nput w SupplyWarehouse none 200 0 0\nput t ChinaVehicleSupplyTruck me -100 0 0\nat 0.5 t dock w',3)
scene('money','workers',120,'put s GLASupplyStash me -200 0 0\nput w SupplyWarehouse none 150 0 0\nput t GLAInfantryWorker me -100 0 0\nput u GLAInfantryWorker me -100 30 0\nat 0.5 t dock w\nat 0.5 u dock w',3)
scene('money','hacker',120,'put h ChinaInfantryHacker me 0 0 0\nat 0.5 h hack',1)
scene('money','hackers inside',120,C+'put i ChinaInternetCenter me 0 0 0\nput h ChinaInfantryHacker me 100 0 0\nput k ChinaInfantryHacker me 110 20 0\nat 0.5 h enter i\nat 0.5 k enter i',1)
scene('money','black market',120,'put m GLABlackMarket me 0 0 0',1)
scene('money','oil derrick',120,'put m TechOilDerrick me 0 0 0',1)
# special powers
for o,p in [('AmericaCommandCenter','SuperweaponParadropAmerica'),('ChinaNuclearMissileLauncher','SuperweaponNeutronMissile'),('GLAScudStorm','SuperweaponScudStorm'),('ChinaCommandCenter','SpecialPowerSpySatellite')]:
    scene('power','charge '+p,380,P+C.replace('put p','put r').replace('put q','put s').replace('200 0','-250 0')+f'put o {o} me 0 0 0\nat 60 o charge {p}\nat 240 o charge {p}\nat 370 o charge {p}',1)
T='put t1 ChinaTankBattleMaster foe 250 0 0 noattack hold\nput t2 ChinaTankBattleMaster foe 290 30 0 noattack hold\nput t3 AmericaPowerPlant foe 250 -90 0 noattack\nput t4 GLAInfantryRebel foe 270 -20 0 noattack hold\n'
for o,p,s in [('GLAScudStorm','SuperweaponScudStorm',60),('ChinaNuclearMissileLauncher','SuperweaponNeutronMissile',60),('ChinaCommandCenter','SuperweaponArtilleryBarrage',40),('AmericaCommandCenter','SuperweaponA10ThunderboltMissileStrike',50),('AmericaCommandCenter','SuperweaponDaisyCutter',60),('AmericaCommandCenter','SuperweaponSpectreGunship',60),('ChinaCommandCenter','SuperweaponEMPPulse',70),('GLACommandCenter','SuperweaponAnthraxBomb',70),('AmericaCommandCenter','SuperweaponParadropAmerica',70),('GLACommandCenter','SuperweaponGPSScrambler',60)]:
    scene('power','use '+p,s,P+C.replace('put p','put r').replace('put q','put s').replace('200 0','-250 0')+f'put o {o} me -200 0 0\n{T}put m AmericaTankCrusader me 210 60 0 hold\nat 1 o power {p} 250 0')
scene('power','ParticleUplink',60,P+'put o AmericaParticleCannonUplink me -200 0 0\n'+T+'at 1 o power SuperweaponParticleUplinkCannon 250 0')
# hiding, finding, taking
scene('stealth','rebel hides',30,'put a GLAInfantryRebel me 0 0 0\nat 0 a research Upgrade_GLACamouflage\nput x AmericaTankCrusader foe 100 0 180 noattack\nat 10 a attack x',2)
scene('stealth','kell and radar van',40,'put a GLAInfantryJarmenKell foe 0 0 0 noattack hold\nput v GLAVehicleRadarVan me -400 0 0 track\nat 5 v move 0 60',2)
scene('stealth','pathfinder finds',30,'put a GLAInfantryJarmenKell foe 150 0 0 noattack hold\nput v AmericaInfantryPathfinder me -100 0 0 track\nat 3 v attack a',2)
scene('stealth','capture',60,'put a AmericaInfantryRanger me -80 0 0 track\nput b ChinaPowerPlant foe 0 0 0 noattack\nat 0 a research Upgrade_InfantryCaptureBuilding\nat 1 a power SpecialAbilityRangerCaptureBuilding b',2)
scene('stealth','lotus capture',60,'put a ChinaInfantryBlackLotus me -200 0 0 track\nput b AmericaPowerPlant foe 0 0 0 noattack\nat 1 a power SpecialAbilityBlackLotusCaptureBuilding b',2)
scene('stealth','lotus vehicle',60,'put a ChinaInfantryBlackLotus me -200 0 0 track\nput b AmericaTankCrusader foe 0 0 0 noattack hold\nat 1 a power SpecialAbilityBlackLotusDisableVehicleHack b',2)
scene('stealth','burton charge',40,'put a AmericaInfantryColonelBurton me -100 0 0 track\nput b ChinaPowerPlant foe 0 0 0 noattack\nat 1 a power SpecialAbilityColonelBurtonTimedCharges b',2)
# movement: straight, turning, back
for u in ['AmericaTankCrusader','ChinaTankOverlord','AmericaVehicleHumvee','GLAVehicleCombatBike','GLAVehicleRocketBuggy','GLAVehicleTechnical','AmericaInfantryRanger','ChinaInfantryRedguard','GLAInfantryWorker','AmericaVehicleComanche','ChinaVehicleHelix','AmericaVehicleChinook','ChinaVehicleSupplyTruck','AmericaVehicleDozer','ChinaTankGattling','AmericaTankMicrowave']:
    scene('move',u,34,f'put a {u} me -250 0 0 track\nat 0.5 a move 200 0\nat 18 a move -100 80',1)
scene('move','raptor',60,P+'put f AmericaAirfield me -200 0 0\nput b ChinaPowerPlant foe 300 0 0 noattack\nat 0.5 f train AmericaJetRaptor\nat 20 AmericaJetRaptor attack b')
for u in ['AmericaVehicleComanche','ChinaVehicleHelix','AmericaVehicleChinook']: scene('fall','dying '+u,20,f'put a {u} me 0 0 0 track\nat 3 a kill',6)
scene('fall','tower topples',20,'put a GLAVictoryStatue_Topple none 0 0 0 track\nput b AmericaTankCrusader me 40 0 0 hold\nput c AmericaTankCrusader me 0 40 0 hold\nput d AmericaTankCrusader me -40 0 0 hold\nput e AmericaTankCrusader me 0 -40 0 hold\nat 1 a kill',8)
scene('fall','lamp topples',10,'put a StreetLamp none 0 0 0 track\nput b AmericaTankCrusader me -60 0 0\nat 0.5 b move 100 0',2)
# attack-move and guard
E3='put e1 GLAVehicleTechnical foe 0 60 180 health=0.6\nput e2 GLAInfantryRebel foe 60 -40 180\nput e3 GLATankScorpion foe 120 30 180 health=0.5\n'
for u in ['AmericaTankCrusader','AmericaInfantryRanger','ChinaTankGattling','GLAVehicleQuadCannon','AmericaVehicleComanche','AmericaVehicleHumvee']:
    scene('orders','amove '+u,60,'\n'.join(f'put a{i} {u} me -300 {i*30-45} 0 track' for i in range(4))+'\n'+E3+'\n'.join(f'at 0.5 a{i} amove 350 {i*30-45}' for i in range(4)))
    scene('orders','guard '+u,60,'\n'.join(f'put a{i} {u} me 0 {i*30-45} 0 track' for i in range(3))+'\nput e ChinaTankBattleMaster foe 420 0 180 noattack health=0.7 track\nput g ChinaVehicleSupplyTruck foe 420 100 180 track\n'+'\n'.join(f'at 0.5 a{i} guard 0 {i*30-45}' for i in range(3))+'\nat 3 e move 80 0\nat 25 g move -300 100')
    scene('orders','stay '+u,40,f'put a {u} me 0 0 0 track\nput e ChinaTankBattleMaster foe 420 0 180 noattack track\nat 0.5 a guard 0 0 stay\nat 3 e move 60 0\nat 14 e move 420 0',4)
scene('orders','guard object',50,'put h AmericaVehicleDozer me 0 0 0 track\nput a AmericaTankCrusader me -40 40 0 track\nat 0.5 a guardobj h\nat 3 h move 250 0\nput e GLATankScorpion foe 330 -60 180 health=0.4',6)
# A guard that is shot at by a second enemy (audit row 26, a rule of the community that is kept): it stays on its target, and goes home first when it is on its way back.
scene('orders','guard shot while fighting',30,'put a AmericaTankCrusader me 0 0 0 track endless\nput e ChinaTankBattleMaster foe 140 0 180 noattack hold endless\nput f GLAVehicleRocketBuggy foe -285 0 0 hold endless\nat 0.5 a guard 0 0\nat 8 f attack a\nat 20 e kill',6)
scene('orders','guard shot on the way home',45,'put a AmericaTankCrusader me 0 0 0 track endless\nput e ChinaTankBattleMaster foe 260 0 180 noattack hold endless\nput f GLAVehicleRocketBuggy foe 200 230 -90 hold endless\nat 0.5 a guard 0 0\nat 13 e kill\nat 13.2 f attack a\nat 25 f stop',6)
scene('orders','retaliate',40,'put a AmericaTankCrusader me 0 0 0 track\nput b AmericaTankCrusader me 0 40 0 track\nput e GLAVehicleRocketBuggy foe 290 0 180 track\nat 1 e attack a',6)

args=sys.argv[1:]; n=8; verbose=False; pick=[]
while args:
    a=args.pop(0)
    if a=='-n': n=int(args.pop(0))
    elif a=='-v': verbose=True
    else: pick.append(a)
chosen=[s for s in scenes if not pick or s[0] in pick or any(p in s[1] for p in pick)]
tag='play-check'+(('-'+re.sub(r'\W','',pick[0])) if pick else '')
lab=f'{R}/out/{tag}.lab'; numbers={}
with open(lab,'w') as f:
    for i,(g,name,secs,rep,ls) in enumerate(chosen): f.write(f'scene s{i} {secs} {n if "-n" in sys.argv else rep or n}\n'+'\n'.join(ls)+'\n')
procs=[]
for rate in (30,60):
    u=f'{R}/out/app-user-{tag}{rate}'; os.makedirs(u,exist_ok=True)
    procs.append(subprocess.Popen([f'{R}/agents/{A}/app_test',f'{R}/run-full/',f'{R}/run-full/ZH_Generals/',u+'/','3000','match='+os.environ.get('MAP','Maps\\Twilight Flame.map')],stdout=open(f'{R}/out/{tag}{rate}.log','w'),stderr=subprocess.DEVNULL,env=dict(os.environ,ZHE_STEPS=str(rate),ZHE_LAB=lab)))
for p in procs: p.wait()
def read(rate):
    out={}; cur=None; ok=False
    for l in open(f'{R}/out/{tag}{rate}.log',errors='replace'):
        if not l.startswith('LAB'): continue
        w=l.split()
        if w[1]=='scene':
            i=int(w[2][1:]); cur={}; out.setdefault(i,[]).append(cur); assert int(w[6])==rate,'wrong rate'; shots={}; path={}
            continue
        if w[1]=='finished': ok=True; continue
        if w[1] not in('E','P'):
            print(rate,l.strip()); continue
        if 'Debris' in l or 'DeadHull' in l: continue
        t=float(w[2])
        if w[1]=='P': path.setdefault(w[3],[]).append((t,)+tuple(map(float,w[4:8])))
        else:
            k=w[3]; who=w[4] if len(w)>4 else ''
            if k=='health':
                d=float(w[5]); k='hurt' if d<0 else 'heal'
                cur[f'{who} {k} total']=cur.get(f'{who} {k} total',0)+abs(d)
                cur[f'{who} {k} each']=max(abs(d),cur.get(f'{who} {k} each',0))
                if k=='hurt' and f'{who} hurt first' not in cur and w[8]!='0': cur[f'{who} hit from']=float(w[8])
            elif k=='money': cur['money total']=cur.get('money total',0)+float(w[4]); who='in' if float(w[4])>0 else 'out'
            elif k=='REFUSED': k='REFUSED '+' '.join(w[4:]); who=''
            elif k=='charge': cur[f'charge at {t:.0f}']=float(w[5]); continue
            elif k in('status','owner'): k+=' '+(w[5] if len(w)>5 else '')
            b=f'{who} {k}'.strip()
            cur.setdefault(b+' first',t); cur[b+' last']=t; cur[b+' count']=cur.get(b+' count',0)+1
        if w[1]=='P':
            p=path[w[3]]; a=w[3]
            cur[a+' x at end'],cur[a+' y at end']=p[-1][1],p[-1][2]
            if len(p)>1: cur[a+' way']=cur.get(a+' way',0)+((p[-1][1]-p[-2][1])**2+(p[-1][2]-p[-2][2])**2)**.5
            for m in(5,10,20): 
                if abs(t-m)<.01: cur[f'{a} x at {m}'],cur[f'{a} y at {m}'],cur[f'{a} z at {m}'],cur[f'{a} angle at {m}']=p[-1][1:]
            if len(p)>1 and (abs(p[-1][1]-p[-2][1])+abs(p[-1][2]-p[-2][2]))>.05: cur[a+' stops at']=t
    if not ok: print('NOT FINISHED at',rate)
    return out
x,y=read(30),read(60); same=0; bad=0
for i,(g,name,secs,rep,ls) in enumerate(chosen):
    a,b=x.get(i,[]),y.get(i,[]); lines=[]
    if not a or not b: print(f'{g}: {name}: no result'); bad+=1; continue
    keys=[]; [keys.append(k) for r in a+b for k in r if k not in keys]
    for k in keys:
        va=[r[k] for r in a if k in r]; vb=[r[k] for r in b if k in r]
        ma=st.mean(va) if va else float('nan'); mb=st.mean(vb) if vb else float('nan'); da=st.pstdev(va) if va else 0; db=st.pstdev(vb) if vb else 0
        often=abs(len(va)/len(a)-len(vb)/len(b))>0.5
        noise=((da**2+db**2)/max(1,min(len(va),len(vb))-1))**.5 if len(a)>1 else 0
        isTime=re.search(' (first|last|stops at)$',k); least=0.1+0.005*abs(ma) if isTime else 2+.02*abs(ma) if re.search(' (x|y|z|angle) at|way$|from$',k) else .02*abs(ma)+.01
        off=often or (va and vb and abs(ma-mb)>least+3*noise)
        if off: bad+=1
        else: same+=1
        if off or verbose: lines.append(f"  {'DIFFERENT' if off else '         '} {k}: {ma:.3f} +-{da:.2f} ({len(va)}) at 30, {mb:.3f} +-{db:.2f} ({len(vb)}) at 60")
    if '>' in name and not any(re.search(r'(shot|hurt) (first|count)$',k) for k in keys): lines.append('  EMPTY: nothing fired, this scene proves nothing'); bad+=1
    if lines or verbose: print(f'{g}: {name}'); print('\n'.join(lines))
print(f'{len(chosen)} scenes, {same} numbers agree, {bad} differ')
