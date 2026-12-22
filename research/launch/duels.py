from arena import *
from collections import Counter
import sqlite3
base=Path(__file__).resolve().parent
lookup={c['id']:c for c in json.loads((base/'card.json').read_text(encoding='utf8'))['data']}
types={}
for p in DBS:
 with sqlite3.connect(p.as_uri()+'?mode=ro',uri=True) as db:types.update(db.execute('select id,type from datas'))
decks={'Blue-Eyes':'BlueEyes','Blackwing':'Blackwing','Dark Magician':'DarkMagician','Sky Striker':'SkyStriker','Lightsworn':'Lightsworn','Cyber Dragon':'CyberDragon','Witchcrafter':'Witchcraft','Altergeist':'Altergeist','Salamangreat':'Salamangreat','Mathmech':'Mathmech','Nekroz':'Nekroz','Trickstar':'Trickstar','Gravekeeper':'Gravekeeper'}
def matches(c,k):
 return (k==c.get('archetype') or k.lower() in c['name'].lower() or '"'+k.lower() in c['desc'].lower())
def selections():
 for cid,c in lookup.items():
  dt=c['misc_info'][0].get('ocg_date','')
  if not ('2021-01-01'<=dt<='2027-03-31' and cid in types and not types[cid]&0x4802040):continue
  for k,d in decks.items():
   if matches(c,k):
    yield d,cid
    break
def load(d):return tr.check((tr.OUT/'Decks'/f'AI_{d}.ydk').read_text(encoding='utf-8-sig'))
tests=list(selections())
pool={d:load(d) for d in set([d for d,c in tests]+list(ENEMIES))}
runs=base/'runs'
runs.mkdir(exist_ok=True)
def task(args):
 seq,(d,cid,i)=args
 file=runs/f'{d}-{cid}-{i}.json'
 if file.exists():return True
 enemy=ENEMIES[i%4];first=(i//4)%2
 seed=4137100+i*103+list(decks.values()).index(d)*3101
 rng=random.Random(seed)
 zones=[shuffled(pool[k],rng) for k in (d,enemy)]
 ref=zones[0][0][0]
 if cid:zones[0][0][0]=cid
 assert 40<=len(zones[0][0])<=60
 for t in range(2):
  try:
   result=do_duel((seq,enemy,first,seed),False,zones,30000+((seq*2+t)%9400))
   tr.dump(file,dict(d=d,cid=cid,i=i,ref=ref,seed=seed,enemy=enemy,first=first,**result))
   return True
  except Exception as e:
   import traceback
   msg=traceback.format_exc()
 print('failed',d,cid,i,msg[-420:],flush=True)
 return False
if __name__=='__main__':
 size=int(sys.argv[1]);jobs=[(d,c,i) for i in range(size) for d,c in (list(dict.fromkeys((d,0) for d,c in tests))+tests)]
 print(len(tests),len(jobs),BOT,HOST,flush=True)
 if len(sys.argv)>3:jobs=[('BlueEyes',0,0),('BlueEyes',101404001,0),('BlueEyes',101404001,4)]
 with ThreadPoolExecutor(11) as poolx:
  for j,res in enumerate(poolx.map(task,enumerate(jobs))):
   if j%50==0:print(j,flush=True)


