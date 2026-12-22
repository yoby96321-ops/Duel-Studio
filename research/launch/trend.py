"""Season-level expanding-window validation. No next-quarter deck statistics in X."""
import json,re,math,os
from pathlib import Path
from collections import defaultdict,Counter
import numpy as np
import pandas as pd
from sklearn.linear_model import LogisticRegression
from sklearn.pipeline import make_pipeline
from sklearn.preprocessing import StandardScaler
import joblib
base=Path(__file__).resolve().parent
def read(name):return json.loads((base/name).read_text(encoding='utf-8-sig'))
cards=read('card.json')['data']
h=read('../data/seasons.json')
current=read('../data/current.json')
out=base/'results';out.mkdir(exist_ok=True)
zh={'Elfnote':'耀聖','Raise Moon':'升月','Amazoness':'亞馬遜','Chaos':'混沌','Sacred Beast':'三幻魔','Kewl Tune':'殺手旋律','Sky Striker':'閃刀姬','Blue-Eyes':'青眼','Vanquish Soul':'征服之魂','Yummy':'美味獸','Ryzeal':'雷熱渦爐','Maliss':'碼麗絲','Mitsurugi':'巳劍','Branded':'烙印','Light and Darkness Ritual':'光與闇的儀式','Toon':'卡通','Unchained':'破械','Infernity':'永火','Endless Darkness':'無盡黑暗','Piña':'皮納（Piña）','Dark Tuner':'黑暗協調','Diabell':'迪亞貝爾','Arcana Force':'秘儀之力','Earthbound':'地縛','Archfiend':'惡魔','Satisfaction':'滿足','Labrynth':'白銀城','White Forest':'白之森','Dracotail':'星辰','Snake-Eye':'蛇眼','Blitzclique':'雷盟','Trirealm Rift':'異解△','Rikka':'六花','Cyber Dragon':'電子龍','Lunalight':'月光','Memento':'記憶物','K9':'K9','Salamangreat':'轉生炎獸','Magistus':'大賢者','Cubic':'方界','Reindsurm':'馴鹿','Winter Raven':'冬鴉','Ghostrick':'鬼計','Marincess':'海晶少女','Sun God':'太陽神','Sangen':'燦幻','A-to-Z':'A 至 Z','Zenet':'塞尼特','Artmage':'神藝','Dark Magician':'黑魔導','Ryu-Ge':'龍華','HERO':'英雄','Phantom Knights':'幻影騎士團','Lightsworn':'光道','Exosister':'驅魔修女','Snake-Eyes':'蛇眼系','Orcust':'天琴','Nahash':'納哈什','Witchcrafter':'魔女工坊','Fairy Tail':'妖精傳姬','Shaddoll':'影依','Thunder Dragon':'雷龍','Dragon Ruler':'征龍','Blackwing':'黑羽','Crystron':'水晶機巧'}
inv={v:k for k,v in zh.items()}
def quarter(dt):
 y,m=map(int,re.split('[.-]',dt)[:2]);return 4*y+(m-1)//3
def qname(t):return f'{t//4}.{(t%4)*3+1:02d}'
def leaders(q):
 return dict(sorted(q['counts'].items(),key=lambda t:-t[1])[:5])
def pack(c):
 k=c.get('archetype')
 # One base family per card. Use explicit effect references for support sub-families.
 if k in ('Endless Darkness','with Eyes of Blue') or '"blue-eyes' in c['desc'].lower():return 'Blue-Eyes'
 if k=='Satisfaction' or '"infernity' in c['desc'].lower():return 'Infernity'
 return k
def flags(c):
 d=c['desc'].lower()
 return dict(special=int('special summon' in d),search=int(bool(re.search(r'from your deck to your hand|add .{1,120}from your deck|draw \d',d))),
 interrupt=int(bool(re.search('negate|quick effect|during your opponent',d))),remove=int(bool(re.search('destroy|banish|return .{0,40} to the hand',d))),
 recover=int('from your gy' in d or 'in your gy' in d),restrict=int('you cannot' in d),once=int('once per turn' in d),
 normal=int('normal summon' in d),spell=int('Spell' in c['type']),trap=int('Trap' in c['type']),level=int(c.get('level') or 0),length=len(d))
packages=defaultdict(lambda:defaultdict(list))
for c in cards:
 dt=c['misc_info'][0].get('ocg_date');k=pack(c)
 if dt and k and c['type']!='Token':packages[quarter(dt)][k].append(c)
quarterly={quarter(q['season']):q for q in h}
now=quarter(current['env'])
quarterly[now]=dict(season=current['env'],n=current['n'],counts={inv.get(k,k):v for k,v in current['counts'].items()})
assert len(quarterly)==20 and sorted(quarterly)==list(range(now-19,now+1))
def design(t,scenario):
 # Only older leaderboard names plus families with dated products, never the target leaderboard.
 last=leaders(quarterly[t-1]);previous=sorted(k for k in quarterly if k<t)
 ranked=[leaders(quarterly[s]) for s in previous]
 cohorts=defaultdict(Counter)
 for s,ar in packages.items():
  if s<t or (s==t and scenario):
   for k,cs in ar.items():cohorts[k][s]=len(cs)
 known=set(cohorts).union(*[set(z) for z in ranked])
 if t>now:known.update(quarterly[now]['counts'])
 rows=[]
 for k in sorted(known):
  age=next((j for j,z in enumerate(ranked[::-1]) if k in z),12)
  counts=cohorts[k]
  n=counts[t]; recent=counts[t-1]; prev=sum(v for s,v in counts.items() if s<t-1)
  changes=[c for s in (t-1,t) if s<t or scenario for c in packages[s].get(k,[])]
  effects=[flags(c) for c in changes]
  rows.append(dict(target=qname(t),series=k,tw=zh.get(k,k),last=int(k in last),share=last.get(k,0)/quarterly[t-1]['n'],
    streak=sum(k in z for z in ranked[-3:]),gap=1/(1+age),older=int(age<12 and age>0),
    launch=n,recent=recent,prior=counts[t-2],size=np.log1p(prev),debut=int(prev+recent==0 and n>0),
    new_package=int(min(10,n+recent)>=6 and prev<4),volume=math.sqrt(n+recent),
    **{f:sum(x[f] for x in effects) for f in ['special','search','interrupt','remove','recover','restrict']}))
 return pd.DataFrame(rows)
cols=['last','share','streak','gap','older','launch','recent','prior','size','debut','new_package','volume','special','search','interrupt','remove','recover','restrict']
def evaluate(scenario):
 mode='known_pack' if scenario else 'past_only'
 history=[];predictions=[];stats=[]
 for t in range(now-18,now+2):
  if t==now:continue # unfinished season is never used as a training label
  x=design(t,scenario)
  if len(history)>=8:
   train=pd.concat(history)
   assert train.target.max()<qname(t)
   model=make_pipeline(StandardScaler(),LogisticRegression(C=.015,max_iter=500,solver='lbfgs')).fit(train[cols],train.y)
   x['score']=model.decision_function(x[cols])
   x=x.sort_values(['score','series'],ascending=[False,True]).reset_index(drop=True)
   x['rank']=x.index+1
   x['train_end']=train.target.max()
  if t==now+1:
   x['current_pct']=x.series.map(quarterly[now]['counts']).fillna(0)*100/current['n']
   x.to_csv(out/f'{mode}_forecast.csv',index=False,encoding='utf-8-sig')
   joblib.dump(dict(model=model,features=cols),out/f'{mode}.joblib')
   break
  actual=leaders(quarterly[t]);x['y']=x.series.isin(actual).astype(int)
  if 'score' in x:
   old=set(leaders(quarterly[t-1]));goal=set(actual);top=set(x.series[:5])
   stats.append(dict(season=qname(t),hits=len(top&goal),carry=len(old&goal),outside=len((goal-old)&top),
     eligible=len(goal&set(x.series)),n=len(x),picks=', '.join(x.series[:5]),actual=', '.join(actual)))
   predictions.append(x)
  history.append(x)
 data=pd.DataFrame(stats)
 assert len(data)==10 and data.carry.sum()==27
 data.to_csv(out/f'{mode}_test.csv',index=False,encoding='utf-8-sig')
 pd.concat(predictions).to_csv(out/f'{mode}_detail.csv',index=False,encoding='utf-8-sig')
 print(mode,data[['hits','carry','outside','eligible']].sum().to_dict(),data.hits.to_list())
 print(x[['tw','rank','launch','recent']].head(10).to_string(index=False))
 print(x[x.launch>0][['series','rank','launch']].to_string(index=False))
 return data
if __name__=='__main__':
 for s in [False,True]:evaluate(s)

