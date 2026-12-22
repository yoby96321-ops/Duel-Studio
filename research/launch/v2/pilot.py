import sys;sys.path.insert(0,'..')
from fast import *
base=base/'v2'
os.environ['NPC_DUEL_TIMEOUT']='10'
def task(args):
 idx,(d,y,c,i)=args
 path=base/'pairs'/f'{d}-{y}-{c}-{i}.json'
 if path.exists():return True
 if not hasattr(local,'arena'):
  local.arena=Arena();arenas.append(local.arena)
 a=local.arena
 seed=4017124+(y-2021)*127000+sorted(pool).index(d)*4001+i*31
 enemy=ENEMIES[(i//2)%4];first=i%2
 if d==enemy:enemy='Evilswarm'
 for attempt in range(2):
  try:
   result=a.duel([d,enemy],seed,first,c,36100+(idx*2+attempt)%3700)
   tr.dump(path,dict(deck=d,year=y,card=c,i=i,seed=seed,enemy=enemy,first=first,**result))
   return True
  except Exception:
   msg=traceback.format_exc()
   a.reset()
 print('error',path.name,msg[-540:],flush=True)
 return False
if __name__=='__main__':
 (base/'pairs').mkdir(exist_ok=True)
 ds=[(d,int(lookup[c]['misc_info'][0]['ocg_date'][:4]),c) for d,c in tests if c!=2501624]
 items=list(dict.fromkeys((d,y,0) for d,y,c in ds))+ds
 jobs=[(d,y,c,i) for i in range(int(sys.argv[1])) for d,y,c in items]
 if len(sys.argv)>3:jobs=[('BlueEyes',2027,c,i) for c in [0,101404001] for i in range(2)]
 print(len(jobs),flush=True)
 try:
  with ThreadPoolExecutor(int(os.environ.get('PAR','5'))) as executor:
   for j,ok in enumerate(executor.map(task,enumerate(jobs))):
    if j%100==0:print(j,time.strftime('%H:%M:%S'),flush=True)
 finally:
  for a in arenas:a.close()


