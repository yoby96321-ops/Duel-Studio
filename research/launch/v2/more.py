from simulate import *
s='2027.01'
def series(spec):
 z=[]
 for name,n in spec:
  i=name if isinstance(name,int) else next(i for i,c in lookup.items() if c['name']==name and i==c['id'])
  z.extend([i]*min(n,cap(i,s)))
 return z
def main(fixed):
 assert len(fixed)<=40
 for i in fill*3:
  if len(fixed)<40 and fixed.count(i)<cap(i,s):fixed.append(i)
 return fixed
inf=series([(99177923,3),(56209279,2),(66957584,3),(9059700,3),(51717541,2),(46435376,2),(74148483,1),(86197239,1),('Foolish Burial',1),('One for One',1),('Dark Grepher',2),('Armageddon Knight',1)])
iex=series([(38904695,2),(72896720,1),('Hundred Eyes Dragon',2),('Void Ogre Dragon',1),('Borreload Savage Dragon',1),('Black Rose Dragon',1),('Stardust Dragon',1),('Leviair the Sea Dragon',1),('Abyss Dweller',1),('Number 60: Dugares the Timeless',1),('Saryuja Skull Dread',1),('Knightmare Phoenix',1),('Knightmare Unicorn',1),('Accesscode Talker',1),('Decode Talker',1)])[:15]
pi=series([(101404014,3),(101404015,3),(101404016,3),(101404017,3),(101404056,3),(101404057,3),(101404075,2),('Terraforming',1),('Polymerization',2)])
pex=series([(101404031,2),(101404039,3),(101404040,2),('Number 38: Hope Harbinger Dragon Titanic Galaxy',1),('Number 41: Bagooska the Terribly Tired Tapir',1),('Tornado Dragon',1),('Number 39: Utopia',1),('Stardust Dragon',1),('Knightmare Phoenix',1),('Knightmare Unicorn',1),('Accesscode Talker',1),('Decode Talker',1)])[:15]
def register(d,old,new):
 k=d+'_'+s
 for v,z in enumerate((old,new)):
  validate(z,s);pool[k+str(v)]=z
  (dest/(k+str(v)+'.ydk')).write_text(''.join(tag+'\n'+''.join(str(i)+'\n' for i in zone) for tag,zone in zip(('#main','#extra','!side'),z)),encoding='utf8')
 configs[k]=dict(deck=d,season=s,ids=[],baseline=old,challenger=new)
 print(k,[list(map(len,z)) for z in [old,new]])
register('Infernity',[main(inf+series([(14550855,3),(86547356,2),(49080532,2),(85475641,1),(48144778,1),(12541409,1),(54320860,1),(98954375,1),(17502671,1),(14425515,1)])),iex,[]],
 [main(inf+series([(101404010,3),(101404011,3),(101404012,3),(101404013,2),(101404054,3),(101404055,2),(101404074,1)])),[101404036,101404036,101404037,101404038]+iex[:11],[]])
register('Pina',[main(pi.copy()),pex,[]],[main(pi+series([('Forbidden Lance',3),('Forbidden Chalice',3),('Book of Moon',2)])),pex,[]])
tr.dump(here/'extra.json',{k:v for k,v in configs.items() if k.startswith(('Infernity','Pina'))})
if __name__=='__main__':
 jobs=[(d+'_'+s,i,v) for i in range(int(sys.argv[1])) for d in ('Infernity','Pina') for v in (0,1)]
 try:
  with ThreadPoolExecutor(6) as executor:
   for j,_ in enumerate(executor.map(task,enumerate(jobs,start=2180))):
    if j%40==0:print(j,time.strftime('%H:%M:%S'),flush=True)
 finally:
  for a in arenas:a.close()


