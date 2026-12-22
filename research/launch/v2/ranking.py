import sys
from format_ocg import *
sys.path.insert(0,str(here.parent))
from trend import *
from threadpoolctl import threadpool_limits
threadpool_limits(1)
obs={quarter(s):q for s,q in json.loads((here/'expanded.json').read_text(encoding='utf8')).items()}
assert all(leaders(obs[t])==leaders(q) for t,q in quarterly.items() if t<now)
print('covered',sum(q['n'] for q in obs.values()),sum(len(q['counts']) for q in obs.values()))
obs[now]=quarterly[now]
quarterly.update(obs)
art={a['id']:c for c in cards for a in c['card_images']}
def cuts(t):
 if t>now:return []
 old=rules(qname(t-1));new=rules(qname(t))
 delta={}
 for i in sorted(old.keys()|new.keys()):
  c=art.get(i)
  if not c or old.get(i,3)==new.get(i,3):continue
  delta[c['id']]=(pack(c) or '',c['name'],old.get(i,3)-new.get(i,3))
 return list(delta.values())
def match(k,f,name):
 return k==f or (len(f)>=3 and f in k.split(' / ')) or (len(k)>=3 and (name.startswith(k+' ') or name.endswith(' '+k) or ' '+k+' ' in name))
def features(t,scenario):
 x=design(t,scenario)
 changes=cuts(t)
 shares=lambda j:{k:v/obs[j]['n'] for k,v in obs[j]['counts'].items()}
 prev,older=shares(t-1),shares(t-2)
 extra=[];seen=set(x.series)
 for k in sorted(set(prev).union(older)-seen):
  extra.append(dict.fromkeys(cols,0)|dict(target=qname(t),series=k,tw=zh.get(k,k)))
 if extra:x=pd.concat([x,pd.DataFrame(extra)],ignore_index=True)
 x['pct']=x.series.map(prev).fillna(0)*100
 x['old']=x.series.map(older).fillna(0)*100
 x['cut']=[sum(max(0,n) for f,name,n in changes if match(k,f,name)) for k in x.series]
 x['ease']=[sum(max(0,-n) for f,name,n in changes if match(k,f,name)) for k in x.series]
 x['drop']=np.minimum(3,x.cut)*np.sqrt(x.pct)
 x['depth']=np.log1p(x.pct)
 x['growth']=np.log1p(x.pct)-np.log1p(x.old)
 x['boost']=np.log1p(x.launch+x.recent)
 x['young']=x.boost*(x['size']<np.log(6))
 x['live']=x.boost*np.sqrt(x.pct)
 return x
fields=['depth','growth','last','streak','drop','ease','boost','young','live']
def run(scenario):
 mode='pool' if scenario else 'past'
 train=[];summary=[];alltest=[]
 for t in list(range(quarter('2021.04'),now))+[now+1]:
  x=features(t,scenario)
  if t>=quarter('2024.04'):
   a=pd.concat(train)
   assert a.target.max()<x.target.min()
   model=make_pipeline(StandardScaler(),LogisticRegression(C=.025,max_iter=500)).fit(a[fields],a.y)
   x['score']=model.decision_function(x[fields])
   x=x.sort_values(['score','series'],ascending=[False,True]).reset_index(drop=True)
   x['rank']=x.index+1;x['train_end']=a.target.max()
   if t>now:
    joblib.dump(dict(model=model,fields=fields),here/(mode+'.joblib'))
    x.to_csv(here/(mode+'_forecast.csv'),encoding='utf-8-sig',index=False)
    print(mode,list(x.tw[:10]),list(x[x.launch>0].tw[:5]));break
   target=set(leaders(obs[t]));carry=set(leaders(obs[t-1]));picks=set(x.series[:5])
   outside=set(x[~x.series.isin(carry)].series[:5])
   summary.append(dict(season=qname(t),hits=len(target&picks),carry=len(target&carry),fresh=len((target-carry)&picks),watch=len(target&outside),
    picks=', '.join(x.series[:5]),actual=', '.join(leaders(obs[t])),new_hit=', '.join(sorted((target-carry)&picks)),eligible=len(target&set(x.series))))
   alltest.append(x)
  x['y']=x.series.isin(leaders(obs[t])).astype(int);train.append(x)
 result=pd.DataFrame(summary)
 print(result[['hits','carry','fresh','watch','eligible']].sum(),list(result.hits))
 result.to_csv(here/(mode+'_test.csv'),encoding='utf-8-sig',index=False)
 pd.concat(alltest).to_csv(here/(mode+'_detail.csv'),encoding='utf-8-sig',index=False)
 assert result.carry.sum()==27
if __name__=='__main__':run(False);run(True)

