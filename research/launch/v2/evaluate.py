from format_ocg import *
import csv,sys,random,joblib
from collections import Counter
from sklearn.pipeline import make_pipeline
from sklearn.preprocessing import StandardScaler
from sklearn.linear_model import Ridge,LogisticRegression
import pandas as pd,numpy as np
from scipy.stats import binomtest
def load(f):return json.loads((here/f).read_text(encoding='utf-8-sig'))
def save(x,f):x.to_csv(here/(f+'.csv'),encoding='utf-8-sig',index=False)
def pick(z,c):return any(re.search(r'[APN]'+str(c)+'$',s) for s in z['choices'])
def paired(a,b):
 assert (a['seed'],a['enemy'],a['first'])==(b['seed'],b['enemy'],b['first'])
 assert a['hands'][1]==b['hands'][1]
 assert len(a['hands'][1])==5
 return dict(seed=a['seed'],enemy=a['enemy'],second=a['first'],base=a['win'],new=b['win'],delta=b['win']-a['win'],old_draw=a['draw'],new_draw=b['draw'])
def interval(delta):
 z=np.array(delta)
 return np.percentile(np.random.default_rng(507).choice(z,(15000,len(z))).mean(axis=1)*100,[2.5,97.5])
def package():
 configs=load('manifest.json')|load('extra.json')
 records=[];summ=[];signals={}
 for key,v in configs.items():
  size=96 if v['season']=='2027.01' else 24
  seen=Counter();played=Counter();group=[]
  new=set(sum(v['challenger'],[]))-set(sum(v['baseline'],[]))
  for i in range(size):
   if not all((here/f'logs/{key}_{i}_{side}.json').exists() for side in (0,1)):
    print('Unpaired',key,i);continue
   a,b=[load(f'logs/{key}_{i}_{side}.json') for side in (0,1)]
   d=paired(a,b)
   assert i==a['i']==b['i'] and a['first']==i%2
   for z,label in [(a,'baseline'),(b,'challenger')]:
    deck=v[label][0].copy();random.Random(d['seed']).shuffle(deck)
    assert deck[:5]==z['hands'][0]
   for c in v['ids']:
    seen[c]+=int(c in b['hands'][0]);played[c]+=int(pick(b,c))
   row=dict(key=key,i=i,**d,seen=int(bool(new.intersection(b['hands'][0]))),used=int(any(pick(b,c) for c in new)))
   group.append(row);records.append(row)
  t=pd.DataFrame(group)
  assert t.seed.nunique()==len(t)
  gain=(t.delta>0).sum();loss=(t.delta<0).sum()
  lo,hi=interval(t.delta)
  summ.append(dict(key=key,n=len(t),old=t.base.sum(),new=t.new.sum(),gain=gain,loss=loss,pp=100*t.delta.mean(),low=lo,high=hi,p=binomtest(gain,gain+loss).pvalue if gain+loss else 1,seen=t.seen.sum(),used=t.used.sum()))
  for c in v['ids']:
   signals[c]=dict(package=t.delta.mean(),used=played[c]/len(t),seen=seen[c]/len(t),copies=v['challenger'][0].count(c),
     limits=sum(max(0,3-rules(v['season']).get(card,3)) for card in set(sum(v['challenger'],[]))))
 save(pd.DataFrame(records),'deck_pairs')
 summ=pd.DataFrame(summ);save(summ,'packages')
 print(summ[summ.n>24].to_string(index=False),flush=True)
 assert len(records)>=39*24+3*80 and len(summ)==42 and min(summ.n)>=20 and len(signals)==91
 return signals
def pilot(x,sz):
 orig=pd.read_csv(here/'../results/pairs.csv')
 seeds=set(orig.seed)
 records=[];features=[]
 for z in x.itertuples():
  trials=[]
  for i in range(sz):
   a,b=[load(f'pairs/{z.deck}-{z.year}-{cid}-{i}.json') for cid in (0,z.id)]
   assert a['hands'][0][1:]==b['hands'][0][1:] and b['hands'][0][0]==z.id and b['seed'] not in seeds
   assert b['i']==a['i']==i and b['first']==i%2
   trials.append(dict(id=z.id,i=i,**paired(a,b),chosen=int(pick(b,z.id))))
  records.extend(trials);t=pd.DataFrame(trials)
  assert t.seed.nunique()==sz
  features.append(dict(id=z.id,probe=t.delta.mean(),play=t.chosen.mean()))
 save(pd.DataFrame(records),'probe_pairs')
 return pd.DataFrame(features)
def train(sz):
 signals=package()
 x=pd.read_csv(here/'../results/cards.csv')
 x=x.merge(pilot(x,sz),on='id',validate='one_to_one').merge(pd.DataFrame.from_dict(signals,orient='index'),left_on='id',right_index=True,validate='one_to_one')
 assert len(x)==91
 save(x,'inputs')
 # Same 42 historical labels. Independent simulated probes are available for new cards before their release.
 fields=['probe','play','package','used','limits','copies','search','special','interrupt','remove','high_level','spell','trap']
 tests=[]
 for y in range(2024,2028):
  a=x[x.year<y];b=x[x.year==y].copy()
  assert a.year.max()<y and set(a.id).isdisjoint(b.id)
  reg=make_pipeline(StandardScaler(),Ridge(alpha=80)).fit(a[fields],a.effect)
  clf=make_pipeline(StandardScaler(),LogisticRegression(C=.04,max_iter=500)).fit(a[fields],a.effect>0)
  b['estimate']=reg.predict(b[fields]).clip(-1,1);b['chance']=clf.predict_proba(b[fields])[:,1]
  b['correct']=(b.chance>.5)==(b.effect>0);b['error']=abs(b.effect-b.estimate)
  b['train_last']=a.year.max()
  if y==2027:
   save(b,'preview')
   joblib.dump(dict(fields=fields,regression=reg,classifier=clf),here/'card.joblib')
  else:tests.append(b)
 old=pd.read_csv(here/'../results/lift_test.csv')
 t=pd.concat(tests).merge(old[['id','correct','effect','estimate','error']],on='id',suffixes=('','_old'),validate='one_to_one')
 assert len(t)==42 and (t.effect==t.effect_old).all()
 save(t,'test')
 by_year=t.groupby('year').agg(n=('id','size'),correct=('correct','sum'),original=('correct_old','sum'),mae=('error','mean'),old_mae=('error_old','mean'))
 save(by_year.reset_index(),'annual')
 print(by_year)
 stats=dict(size=sz,n=len(t),mae=t.error.mean()*100,old=t.error_old.mean()*100,zero=t.effect.abs().mean()*100,correct=int(t.correct.sum()),original=int(t.correct_old.sum()),
  positive=int((t.effect>0).sum()),raw=int(((t.probe>0)==(t.effect>0)).sum()),raw_mae=abs(t.probe-t.effect).mean()*100,
  sign=int(((t.estimate>0)==(t.effect>0)).sum()),tp=int(((t.chance>.5)&(t.effect>0)).sum()),calls=int((t.chance>.5).sum()))
 print(stats)
 (here/'metrics.json').write_text(json.dumps(stats,indent=2))
 print(b[['label','estimate','chance','probe','effect']].to_string(index=False))
if __name__=='__main__':train(int(sys.argv[1]) if len(sys.argv)>1 else 24)


