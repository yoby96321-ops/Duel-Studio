from format_ocg import *
from bs4 import BeautifulSoup
history={q['season']:q for q in json.loads((here/'../../data/seasons.json').read_text(encoding='utf8'))}
full={}
for f in sorted((here/'meta').glob('*.html')):
 soup=BeautifulSoup(f.read_text(encoding='utf8'),'html.parser')
 season=f.stem
 ls=max((ul.select('li') for ul in soup.select('ul')),key=len)
 counts={}
 for li in ls:
  v=' '.join(li.get_text(' ',strip=True).split())
  m=re.match(r'^(\d+) (.+?)(?: \(|$)',v)
  if not m:print('skip',v[:50]);continue
  k=m[2].strip();counts[k]=counts.get(k,0)+int(m[1])
 q=history.get(season)
 if q:
  print(season,len(counts),sum(counts.values()),q['n'],[(k,n,counts.get(k)) for k,n in list(q['counts'].items())[:5] if n!=counts.get(k)])
 else:print(season,len(counts),sum(counts.values()),list(counts.items())[:5],[x.get_text(strip=True)[:95] for x in soup.select('p') if 'deck' in x.get_text().lower()][:1])
 full[season]=dict(counts=counts,season=season,n=q['n'] if q else sum(counts.values()),source=f"https://roadoftheking.com/ocg-{season.replace('.','-')}-metagame/")
(here/'expanded.json').write_text(json.dumps(full,ensure_ascii=False,indent=1),encoding='utf8')

