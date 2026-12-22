import sys,csv
sys.path.insert(0,str(__import__('pathlib').Path(__file__).resolve().parent.parent))
from format_ocg import *
from fast import *
from duels import matches,types,decks,Counter
os.environ['NPC_DUEL_TIMEOUT']='10'
art={a['id']:i for i,c in lookup.items() for a in c['card_images']}
for i in set(sum([sum(z,[]) for z in pool.values()],[]))|{23995346}:
 if i not in lookup and i in art:lookup[i]=lookup[art[i]]
def dt(i):
 return period(lookup[i]['misc_info'][0]['ocg_date']) if i in lookup and lookup[i]['misc_info'][0].get('ocg_date') else '9999.01'
def cap(i,s):
 return min(rules(s).get(i,3),rules(s).get(art.get(i,i),3))
def extra(i):return int(bool(types[i]&0x4802040))
fill=[14558127,10045474,97268402,24224830,43898403,83764718,18144506,5318639,73628505,27204311,82732705,94145021,12580477,79571449]
def make(z,s):
 counts=Counter()
 def add(i):
  a=art.get(i,i)
  if i==2501624 or dt(i)>=s or counts[a]>=cap(i,s):return False
  counts[a]+=1;return True
 clean=[[i for i in zone if add(i)] for zone in z[:2]]+[[]]
 for i in fill*3:
  if len(clean[0])<len(z[0]) and add(i):clean[0].append(i)
 assert len(clean[0])==len(z[0])
 return clean
def validate(z,s):
 assert 40<=len(z[0])<=60 and 0<len(z[1])<=15 and not z[2],(s,z)
 count=Counter(art.get(i,i) for i in sum(z,[]))
 for j,zone in enumerate(z):
  for i in zone:assert dt(i)<=s and extra(i)==j and count[art.get(i,i)]<=cap(i,s),(s,i,j)
def build(d,s,ids):
 k=next(k for k,v in decks.items() if v==d)
 z=pool[d]
 if s=='2027.01':z=tr.check((tr.OUT/'Runtime2026/Decks/AI_BE2025.ydk').read_text(encoding='utf-8-sig'))
 old=make(z,s);new=[a.copy() for a in old]
 support=[i for i,c in lookup.items() if i==c['id'] and i in types and dt(i)==s and extra(i) and matches(c,k) and not types[i]&0x4000]
 if s=='2027.01':support=[101404049,101404029,101404001,101404002,101404050,101404002]
 for j in (0,1):
  indices=sorted(range(len(new[j])),key=lambda ix:(matches(lookup[new[j][ix]],k),-new[j].count(new[j][ix]),-ix))
  for i in ids+support:
   if extra(i)!=j or new[j].count(i)>=cap(i,s):continue
   if j and len(new[j])<15:new[j].append(i)
   else:new[j][indices.pop(0)]=i
 validate(old,s);validate(new,s)
 assert set(ids)<=set(new[0])
 return [old,new]
groups={}
for r in csv.DictReader(open(base/'results/cards.csv',encoding='utf-8-sig')):
 groups.setdefault((r['deck'],period(r['release'])),[]).append(int(r['id']))
configs={}
dest=here/'decks';dest.mkdir(exist_ok=True)
log=here/'logs';log.mkdir(exist_ok=True)
for (d,s),ids in sorted(groups.items()):
 key=d+'_'+s
 old,new=build(d,s,ids)
 configs[key]=dict(deck=d,season=s,ids=ids,baseline=old,challenger=new)
 for j,z in enumerate((old,new)):pool[key+str(j)]=z
 for enemy in ENEMIES:
  ek=enemy+'@'+s
  pool[ek]=make(pool[enemy],s);validate(pool[ek],s)
  names[ek]=enemy;profiles[ek]='AI_'+enemy
for k,z in pool.items():
 if '@' in k or '_' in k:
  (dest/(k+'.ydk')).write_text(''.join(tag+'\n'+''.join(str(i)+'\n' for i in zone) for tag,zone in zip(('#main','#extra','!side'),z)),encoding='utf8')
tr.dump(here/'manifest.json',configs);tr.dump(here/'formats.json',source)
def task(args):
 idx,(key,i,side)=args
 file=log/f'{key}_{i}_{side}.json'
 if file.exists():return
 if not hasattr(local,'arena'):
  local.arena=Arena();arenas.append(local.arena)
 a=local.arena
 seed=913100+list(configs).index(key)*10031+i*37
 enemy=ENEMIES[(i//2)%4]+'@'+configs[key]['season']
 for t in range(2):
  try:
   res=a.duel([key+str(side),enemy],seed,i%2,0,30100+(idx*2+t)%9400)
   tr.dump(file,dict(key=key,i=i,side=side,seed=seed,enemy=enemy,first=i%2,**res))
   return
  except Exception:
   msg=traceback.format_exc();a.reset()
 print('FAIL',file.name,msg[-400:],flush=True)
if __name__=='__main__':
 jobs=[(key,i,v) for i in range(int(sys.argv[1])) for key in configs if i<24 or key.endswith('2027.01') for v in (0,1)]
 print('jobs',len(jobs),'groups',len(configs),flush=True)
 try:
  with ThreadPoolExecutor(7) as executor:
   for j,_ in enumerate(executor.map(task,enumerate(jobs))):
    if j%100==0:print(j,time.strftime('%H:%M:%S'),flush=True)
 finally:
  for a in arenas:a.close()

