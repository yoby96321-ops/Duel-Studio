from pathlib import Path
import json,time,re,concurrent.futures as cf,requests,bs4
root=Path(__file__).resolve().parent
b=root/'ban';b.mkdir(exist_ok=True)
d=root/'meta';d.mkdir(exist_ok=True)
def get(t):
 p,u=t
 for i in range(3):
  try:
   if p.exists():break
   res=requests.get(u,timeout=13);res.raise_for_status()
   if p.suffix=='.conf':
    assert b'!' in res.content
   else:assert b'Metagame' in res.content
   p.write_bytes(res.content)
   time.sleep(.45);break
  except Exception as e:
   if i==2:print(p.name,str(e)[:100])
   time.sleep(1)
 if p.exists() and p.suffix=='.conf':
  print(p.name,[x for x in p.read_text(encoding='utf-8-sig').splitlines() if x.startswith('!')][:3],flush=True)
jobs=[]
for c in json.loads((root/'commits.json').read_text(encoding='utf8'))[:29]:
 jobs.append((b/(c['sha'][:7]+'.conf'),f"https://raw.githubusercontent.com/ProjectIgnis/LFLists/{c['sha']}/OCG.lflist.conf"))
for q in json.loads((root/'../../data/seasons.json').read_text(encoding='utf8')):
 jobs.append((d/(q['season']+'.html'),q['source']))
if __name__=='__main__':
 with cf.ThreadPoolExecutor(4) as pool:list(pool.map(get,jobs))

