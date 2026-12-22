from format_ocg import *
import numpy as np,pandas as pd,matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib.font_manager import fontManager
fontManager.addfont('C:/Windows/Fonts/msjh.ttc')
navy='#142940';blue='#355F9D';teal='#007B72';orange='#B14C26';gray='#60778D';line='#DBE4ED'
plt.rcParams.update({'font.family':'Microsoft JhengHei','font.size':14,'axes.edgecolor':line,'axes.spines.top':False,'axes.spines.right':False,'axes.labelcolor':navy,'xtick.color':gray,'ytick.color':gray,'axes.unicode_minus':False,'text.color':navy})
def save(fig,name):
 fig.savefig(here/(name+'.png'),dpi=158,bbox_inches='tight',pad_inches=.12)
 plt.close(fig)
def plot():
 x=pd.read_csv(here/'pool_test.csv')
 y=pd.read_csv(here/'../results/known_pack_test.csv')
 assert list(x.season)==list(y.season)
 fig,ax=plt.subplots(figsize=(11.6,4.55))
 j=np.arange(10)
 ax.set_axisbelow(True);ax.grid(axis='y',color=line)
 for a,c,offset,lbl in [(y.hits,gray,-.255,'舊模型　24 席'),(x.carry,'#B07736',0,'沿用前五　27 席'),(x.hits,teal,.255,'新模型　28 席')]:
  bars=ax.bar(j+offset,a,.23,label=lbl,color=c)
  ax.bar_label(bars,padding=2,fontsize=13,color=c,fontweight='bold')
 ax.set_xticks(j,[str(s)[2:] if not str(s).endswith('.1') else str(s)[2:]+'0' for s in x.season])
 ax.set_yticks(range(6));ax.set_ylim(0,5);ax.set_ylabel('每季命中席次')
 ax.legend(ncol=3,frameon=False,loc='lower center',bbox_to_anchor=(.5,1.01));save(fig,'quarters')
 t=pd.read_csv(here/'test.csv')
 fig,ax=plt.subplots(figsize=(9.8,4.75));ax.set_axisbelow(True);ax.grid(color=line)
 ax.axhline(0,color=gray);ax.axvline(0,color=gray)
 ax.plot([-18,24],[-18,24],ls='--',c=gray,label='預測＝實測')
 for y,c,m in [(2024,blue,'o'),(2025,orange,'^'),(2026,teal,'s')]:
  a=t[t.year==y];ax.scatter(100*a.estimate,100*a.effect,color=c,s=88,marker=m,label=str(y)+' 年',edgecolors='white',alpha=.89,zorder=4)
 ax.set_xlabel('新版預測的勝率差（百分點）');ax.set_ylabel('原測試實測差（百分點）')
 ax.set_xlim(min(-12,t.estimate.min()*100-1),max(15,t.estimate.max()*100+1))
 ax.legend(frameon=False,ncol=4,loc='lower center',bbox_to_anchor=(.5,1.005));save(fig,'scatter')
 p=pd.read_csv(here/'packages.csv');p=p[p.n>24].reset_index(drop=True)
 fig,ax=plt.subplots(figsize=(10.8,4.5))
 ax.axvline(0,c=gray,ls='--');ax.set_axisbelow(True);ax.grid(axis='x',color=line)
 for j,r in p.iterrows():
  c=teal if r.pp>0 else orange
  ax.plot([r.low,r.high],[2-j]*2,c=c,lw=3,marker='|',ms=14)
  ax.scatter(r.pp,2-j,s=142,c=c,zorder=3,edgecolor='white')
  ax.text(r.pp,2.17-j,f'{r.pp:+.1f} 個百分點',color=c,ha='center',fontweight='bold')
  for v in (r.low,r.high):ax.text(v,1.78-j,f'{v:+.1f}',color=gray,ha='center',fontsize=12)
 ax.set_yticks([2,1,0],['青眼','永火','皮納'])
 ax.set_ylim(-.55,2.5);ax.set_xlim(min(-4,p.low.min()-4),max(4,p.high.max()+4));ax.set_xlabel('配法 B 減配法 A 的勝率差（百分點）')
 save(fig,'forest')
if __name__=='__main__':plot()

