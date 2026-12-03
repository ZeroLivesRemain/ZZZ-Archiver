import json,pickle; from pb import parse; from collections import Counter
dm=json.load(open('out/datamine.json')); nap=json.load(open('out/nap.json'))
byId={e['cmd_id']:e for e in nap if e['cmd_id']}; byName={e['name']:e for e in nap}
def unx(b,entry):
    """parse + XOR like crypto::xorProtoFields; returns {field:[values]} with nested dicts"""
    out={}
    fmap={f['number']:f for f in entry['fields']} if entry else {}
    for f,w,v in parse(b):
        spec=fmap.get(f)
        if spec and not spec['is_native_type'] and w==2: v=unx(v,byName.get(spec['type']))
        elif spec and w==0: v=v^(spec['xor_value'] or 0)
        out.setdefault(f,[]).append(v)
    return out
g=lambda d,f,default=0:(d.get(f) or [default])[0]
dec=pickle.load(open('dec.pkl','rb'))
msg=lambda c:unx([b for dr,cc,b in dec if cc==c and dr==0][0],byId[c])
STAT={11102:'hp_',11103:'hp',12102:'atk_',12103:'atk',12202:'impact_',13102:'def_',13103:'def',20103:'crit_',21103:'crit_dmg_',23103:'pen_',23203:'pen',30502:'enerRegen_',31203:'anomProf',31402:'anomMas_',31503:'physical_dmg_',31603:'fire_dmg_',31703:'ice_dmg_',31803:'electric_dmg_',31903:'ether_dmg_',32303:'wind_dmg_'}
C=json.load(open('/home/claude/src/go/libs/zzz/dm/src/dm/character/characterIdMap.json'))
W=json.load(open('/home/claude/src/go/libs/zzz/dm/src/dm/wengine/wengineIdMap.json'))
D=json.load(open('/home/claude/src/go/libs/zzz/dm/src/dm/disc/discIdMap.json')) if __import__('os').path.exists('/home/claude/src/go/libs/zzz/dm/src/dm/disc/discIdMap.json') else {}
di,wi,ai,ae,sk=dm['discInfo'],dm['weaponInfo'],dm['agentInfo'],dm['agentEquip'],dm['agentSkill']
agents=msg(dm['cmdGetAvatarDataScRsp'])[dm['agentData']['agents']]
weps=msg(dm['cmdGetWeaponDataScRsp'])[dm['weaponData']['weapons']]
discs=msg(dm['cmdGetEquipDataScRsp'])[dm['equipData']['discs']]
eng_loc={};disc_loc={}
A=[]
for a in agents:
    key=C.get(str(g(a,ai['id'])),str(g(a,ai['id'])))
    eng_loc[g(a,ai['weaponUid'])]=key
    for e in a.get(ai['dressed_equips'],[]): disc_loc[g(e,ae['uid'])]=key
    s=[g(x,sk['level']) for x in a.get(ai['skills'],[])]
    A.append({'key':key,'level':g(a,ai['level']),'mindscape':g(a,ai['mindscape']),'promotion':g(a,ai['promotion'])-1,'core':s[4]-1,'basic':s[0],'special':s[1],'dodge':s[2],'chain':s[3],'assist':s[5]})
Wl=[{'key':W.get(str(g(w,wi['id'])),'?'),'level':g(w,wi['level']),'phase':g(w,wi['phase']),'modification':g(w,wi['modification']),'location':eng_loc.get(g(w,wi['uid']),'')} for w in weps]
Dl=[]
for d in discs:
    i=g(d,di['id']); ms=d.get(di['mainStat'],[{}])[0]
    Dl.append({'set':D.get(str(i//100*100),i//100*100),'slotKey':str(i%10),'rank':i//10%10+1,'level':g(d,di['level']),'mainStatKey':STAT.get(g(ms,dm['discStat']['key']),'?'),
      'substats':sorted((STAT.get(g(s,dm['discStat']['key']),'?'),g(s,dm['discStat']['add_value'])) for s in d.get(di['subStats'],[])),'location':disc_loc.get(g(d,di['uid']),'')})
exp=json.load(open('/mnt/user-data/uploads/zzz optimizer/latest.json'))
# agents
E_A={c['key']:c for c in exp['characters']}; diffs=Counter()
for a in A:
    e=E_A.get(a['key'])
    if not e: continue
    for k in ('level','mindscape','promotion','core','basic','special','dodge','chain','assist'):
        if a[k]!=e[k]: diffs[k]+=1
print('agents decoded',len(A),'matched',sum(a['key'] in E_A for a in A),'field mismatches',dict(diffs))
# engines
ew=Counter((w['key'],w['level'],w['phase'],w['modification'],w['location']) for w in exp['wengines'])
cw=Counter((w['key'],w['level'],w['phase'],w['modification'],w['location']) for w in Wl if w['key']!='?')
print('engines decoded',len(Wl),'identical to export entries',sum((cw&ew).values()),'of',sum(ew.values()))
# discs: compare S rank lvl15 with export (set names via key normalisation)
norm=lambda s:str(s).lower().replace(' ','').replace("'","").replace('-','')
ed=Counter((norm(d['setKey']),d['slotKey'],d['mainStatKey'],tuple(sorted((s['key'],s['upgrades']) for s in d['substats'])),d['location']) for d in exp['discs'])
cd=Counter((norm(d['set']),d['slotKey'],d['mainStatKey'],tuple(d['substats']),d['location']) for d in Dl if d['rank']==5 and d['level']==15)
print('discs decoded',len(Dl),'S lvl15',sum(cd.values()),'identical to export entries',sum((cd&ed).values()),'of',sum(ed.values()))
print('unknown stats',sum(1 for d in Dl if d['mainStatKey']=='?' or any(s[0]=='?' for s in d['substats'])), 'sample',Dl[0])
