from pathlib import Path
import re,json
here=Path(__file__).resolve().parent
def period(dt):
 y,m=map(int,re.split('[.-]',dt)[:2])
 return f'{y}.{(m-1)//3*3+1:02}'
lists={};source={}
for c in json.loads((here/'commits.json').read_text(encoding='utf8'))[:29]:
 p=here/'ban'/(c['sha'][:7]+'.conf')
 v=p.read_text(encoding='utf-8-sig')
 s=period(re.search(r'!(\d+\.\d+)',v)[1])
 if s in lists:continue
 lists[s]={int(a):int(b) for a,b in re.findall(r'^(\d+)\s+([012])\b',v,re.M)}
 assert len(lists[s])>80
 source[s]=[c['sha'],c['commit']['committer']['date']]
assert len(lists)==24
def rules(s):return lists[s if s!='2027.01' else '2026.10']

