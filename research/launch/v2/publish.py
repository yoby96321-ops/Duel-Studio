from format_ocg import *
import pandas as pd
def read(f):return pd.read_csv(here/(f+'.csv'))
m=json.loads((here/'metrics.json').read_text())
f=read('pool_forecast');s=read('pool_test');v=read('preview');p=read('packages');p=p[p.n>24]
assert (s.hits.sum(),s.carry.sum(),s.watch.sum(),s.fresh.sum())==(28,27,11,3)
assert list(p.n)==[94,96,96] and list(p.new)==[87,56,39]
assert m['n']==42 and m['size']==24
table=[['系列','本季上位占比','本季新卡','下季新卡','預測名次']]
for _,a in pd.concat([f.head(5),f[f.launch>0].head(5)]).iterrows():
 table.append([a.tw,f'{a.pct:.2f}%' if a.pct else '未列出',str(a.recent)+' 張',str(a.launch)+' 張',str(a['rank'])])
new=[['青眼支援卡（暫譯）','預估增幅','提升機率','實測增幅','試跑勝局（24 局）']]
for a in v.sort_values('chance',ascending=False).itertuples():
 new.append([a.label,f'{a.estimate*100:+.2f}',f'{a.chance*100:.1f}%',f'{a.effect*100:+.2f}',f'{round(24*a.probe):+d} 勝'])
new[0][-1]='試跑勝差（24 對）'
stats=[['評估項目','新版','原模型','簡單基準'],['前五命中（已知整季卡表）','28 / 50','24 / 50','沿用前五 27 / 50'],['前五命中（只用已發售卡）','28 / 50','25 / 50','沿用前五 27 / 50'],['榜外另選五組，命中新進席','11 / 23','7 / 23','前五名單命中 3 / 23'],['單卡平均絕對誤差（百分點）',f"{m['mae']:.2f}",'9.42','猜零差 9.82'],['單卡能否提升勝率',f"{m['correct']} / 42",'20 / 42','全猜提升 22 / 42']]
stats[3][-1]='依新卡數 '+str(int(pd.read_csv(here/'../results/known_pack_rising.csv').simple.sum()))+' / 23'
def page(title,table,a,b):return dict(title=title,table=table,notes=[a,b])
data=dict(schema=1,pages=[
 page('2027.01 OCG　前五預測與新卡系列觀察',table,'上方五列為預測前五，下方列出有新卡的五個系列。名次依模型分數排序。','本季樣本 711 副。下季暫沿用 2026.10 禁限表，未列出表示樣本中未見。'),
 page('單卡起手對照　增幅以百分點表示',new,'實測為原 16 對，試跑另用 24 對。整副自然洗牌的勝局數如下（機器人模擬）。','青眼 60 至 87 勝（94 對）　永火 15 至 56 勝、皮納兩配法 29 至 39 勝（各 96 對）'),
 page('歷史回測　10 季排名與 42 張新卡',stats,'完整卡表可能含季初未知的新卡。新版只領先沿用榜單一席，尚未證明穩定優勢。','牌組編輯可選「研究」牌組。下方三個青眼按鈕仍是舊版規則情境。')])
assert [len(a['table']) for a in data['pages']]==[11,8,6]
(here/'season-research.json').write_text(json.dumps(data,ensure_ascii=False,indent=1),encoding='utf8')


