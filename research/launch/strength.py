"""Predict change in conditional win fraction for a single forced opening slot."""
from trend import *
import csv,sys,collections
bank={c['id']:c for c in cards}
names={101404001:'被引導的幻獸－青眼亞白龍',101404002:'水晶雲龍',101404003:'突擊斬擊翼龍',101404004:'暗道化師 薩奇（祭品）',101404027:'青眼混沌 MAXIMUM 龍',101404050:'新混沌型態',101404051:'次元昇華'}
def paired(size):
 runs={}
 for path in (base/'pairs').glob('*.json'):
  z=json.loads(path.read_text(encoding='utf8'))
  if z['i']>=size:continue
  key=(z['deck'],z['year'],z['card'],z['i'])
  assert key not in runs
  runs[key]=z
 obs=[]
 for (deck,year,c,i),z in sorted(runs.items()):
  if not c or (deck,year,0,i) not in runs: continue
  ref=runs[deck,year,0,i]
  assert (z['seed'],z['first'],z['enemy'])==(ref['seed'],ref['first'],ref['enemy'])
  assert z['hands'][1]==ref['hands'][1] and z['hands'][0][1:]==ref['hands'][0][1:] and z['hands'][0][0]==c
  assert int(bank[c]['misc_info'][0]['ocg_date'][:4])==year
  obs.append(dict(deck=deck,year=year,id=c,seed=z['seed'],opponent=z['enemy'],second=z['first'],replaced=ref['hands'][0][0],
       base_win=ref['win'],new_win=z['win'],draw=z['draw'],old_draw=ref['draw'],delta=z['win']-ref['win'],selected=int(any(re.search(r'[APN]'+str(c)+'$',x) for x in z['choices']))))
 df=pd.DataFrame(obs)
 df.to_csv(out/'pairs.csv',index=False,encoding='utf-8-sig')
 records=[]
 for (deck,year,c),g in df.groupby(['deck','year','id']):
  if len(g)!=size:continue
  assert g.seed.nunique()==size and g.second.sum()==size//2
  card=bank[c]
  f=flags(card)
  f['high_level']=int(f['level']>=5)
  f['atk']=card.get('atk') or 0
  f['own_hand']=int(bool(re.search('this card (?:is )?in your hand|this card .?from your hand',card['desc'],re.I)))
  f['ritual']=int('Ritual' in card['type'])
  records.append(dict(id=c,name=card['name'],label=names.get(c,card['name']),deck=deck,year=year,release=card['misc_info'][0]['ocg_date'],
   base_wins=g.base_win.sum(),wins=g.new_win.sum(),n=len(g),gain=(g.delta>0).sum(),loss=(g.delta<0).sum(),
   effect=g.delta.mean(),selected=g.selected.sum(),**f))
 x=pd.DataFrame(records)
 assert x.id.nunique()==len(x)
 print('successful engine runs',len(runs),'paired',len(df),'complete cards',len(x),'draws',int(df.draw.sum()),'base draws',int(df.old_draw.sum()))
 return x,len(runs),list(f)
def train(size,final):
 x,n,fields=paired(size)
 if final:assert size==16 and len(x)>=88 and 2501624 not in set(x.id)
 x.to_csv(out/'cards.csv',index=False,encoding='utf-8-sig')
 rows=[];data=[]
 for yr in range(2024,2028):
  tr=x[x.year<yr];te=x[x.year==yr].copy()
  assert len(te) and set(tr.id).isdisjoint(te.id)
  reg=make_pipeline(StandardScaler(),__import__('sklearn').linear_model.Ridge(alpha=80)).fit(tr[fields],tr.effect)
  te['estimate']=np.clip(reg.predict(te[fields]),-1,1)
  te['mean_ref']=tr.effect.mean()
  te['train_end']=int(tr.year.max())
  te['error']=abs(te.estimate-te.effect)
  te['correct']=(te.estimate>0)==(te.effect>0)
  if yr==2027:
   te=te.sort_values('estimate',ascending=False)
   te.to_csv(out/'new_cards.csv',index=False,encoding='utf-8-sig')
   print(te[['label','wins','base_wins','estimate','gain','loss','selected']].to_string(index=False))
   joblib.dump(dict(model=reg,features=fields),out/'lift.joblib')
  else:
   rows.append(dict(year=yr,n=len(te),train=len(tr),mae_pp=100*te.error.mean(),zero_pp=100*te.effect.abs().mean(),correct=te.correct.sum()))
   data.append(te)
 alltest=pd.concat(data)
 alltest.to_csv(out/'lift_test.csv',index=False,encoding='utf-8-sig')
 pd.DataFrame(rows).to_csv(out/'lift_annual.csv',index=False,encoding='utf-8-sig')
 a=alltest
 m=dict(runs=n,complete=len(x),historical=int(sum(x.year<2027)),size=size,tests=len(a),correct=int(a.correct.sum()),mae=100*a.error.mean(),
  zero=100*a.effect.abs().mean(),mean_ref=100*(a.effect-a.mean_ref).abs().mean(),tp=int(((a.estimate>0)&(a.effect>0)).sum()),
  positive=int((a.effect>0).sum()),predicted=int((a.estimate>0).sum()),ties=int((a.effect==0).sum()),by_year=rows)
 print(m)
 (out/'metrics.json').write_text(json.dumps(m,ensure_ascii=False,indent=2,default=int),encoding='utf8')
if __name__=='__main__':train(int(sys.argv[1]) if len(sys.argv)>1 else 16,len(sys.argv)==1)
