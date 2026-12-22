import os,sys,threading,queue,time,re,sqlite3,webbrowser,traceback
from pathlib import Path
import tkinter as tk
from tkinter import ttk,messagebox,filedialog
import studio_train as tr
import studio_events as ev
import auto_series as series
import event_decks
import auto_worker as worker
from PIL import Image,ImageTk
from io import BytesIO
bg='#101628';panel='#1b243c';muted='#b8c9e1';accent='#71e9d0';fg='#f4f7ff'
font='Microsoft JhengHei UI'
def label(p,t='',size=11,c=fg,bg=bg,bold=False,**kw):
    return tk.Label(p,text=t,bg=bg,fg=c,font=(font,size,'bold' if bold else 'normal'),**kw)
def bar(p):
    f=tk.Frame(p,bg=bg);f.pack(fill='x',pady=5);return f
def button(p,t,fn,main=False):
    b=tk.Button(p,text=t,command=fn,relief='flat',bg=accent if main else '#304067',fg=bg if main else fg,activebackground='#9ac9fb',activeforeground=bg,font=(font,10,'bold'),cursor='hand2',padx=10,pady=4,bd=0)
    b.pack(side='left',padx=(0,7));return b
def stamp(t):
    t=int(t);return f'{t//3600:02}:{t//60%60:02}:{t%60:02}'
class Lab:
    def __init__(self,root,job=None,auto=True,pid=None):
        self.pid=pid
        self.root=root;root.title('決鬥研習室  /  '+('訓練機器人' if job else '賽事回放'))
        root.configure(bg=bg,padx=21,pady=15)
        self.q=queue.Queue();self.stop=threading.Event()
        self.running=False;self.playing=False;self.rows=[];self.idx=0;self.job=job
        self.header=label(root,'訓練機器人' if job else '賽事回放',19,accent,bold=True);self.header.pack(anchor='w')
        self.status=label(root,'',10,muted,justify='left',anchor='w',wraplength=640 if job else 900)
        self.progress=ttk.Progressbar(root,mode='determinate')
        if job:
            self.text=job.read_text(encoding='utf-8-sig')
            zones=tr.check(self.text)
            label(root,self.text.splitlines()[0][1:36] or '目前編輯的牌組',15,bold=True).pack(anchor='w',pady=8)
            label(root,'主牌 %d 張    額外 %d 張    備牌 %d 張'%tuple(map(len,zones)),11,accent).pack(anchor='w')
            label(root,'① 對戰四種牌組，探索動點、檢索與額外召喚素材\n② 加入灰流麗干擾，記錄效果無效後仍能展開的路線\n③ 用整條路線及終場評分，通過對戰驗收後加入機器人清單',11,fg,justify='left').pack(anchor='w',pady=16)
            label(root,'同一牌表可重複訓練。初次訓練 48 場，效果因牌組而異。',10,muted).pack(anchor='w')
            self.progress.pack(fill='x',pady=10);self.status.pack(fill='x',pady=6)
            self.status.config(width=62,height=4)
            h=bar(root);button(h,'停止訓練',self.stop.set);button(h,'再訓練 48 場',self.train);button(h,'關閉',self.close)
            if auto:root.after(200,self.train)
        else:
            label(root,'選擇賽事',11,muted).pack(anchor='w',pady=(10,4))
            self.pick=ttk.Combobox(root,state='readonly',font=(font,11),width=63)
            self.pick.pack(fill='x',pady=5)
            self.pick.bind('<<ComboboxSelected>>',lambda _:self.load())
            self.title=label(root,'',11,fg,justify='left',anchor='w',wraplength=570)
            self.title.pack(fill='x',pady=(12,5))
            self.detail=label(root,'',10,muted,justify='left',anchor='w',wraplength=570)
            self.detail.pack(fill='x',pady=(0,12))
            self.series=tk.Frame(root,bg=panel,padx=14,pady=12)
            self.heading=label(self.series,'',13,accent,panel,True)
            self.heading.pack(anchor='w')
            self.summary=label(self.series,'',10,fg,panel,justify='left',wraplength=550)
            self.summary.pack(anchor='w',pady=(5,8))
            self.line=tk.Frame(self.series,bg=panel)
            self.line.pack(fill='x')
            self.games=[]
            h=self.actions=bar(root)
            self.playbtn=button(h,'播放轉播紀錄',self.play)
            self.setup=button(h,'一鍵配置雙方牌組',self.install)
            self.searchbtn=button(h,'搜尋新賽事',self.search)
            self.progress.pack(fill='x',pady=(10,3))
            self.status.config(wraplength=560)
            self.status.pack(fill='x')
            self.event={}
            self.refresh()
            if auto:
                cache=ev.STORE/'studio-vods.json'
                worker.launch(refresh=not cache.exists() or time.time()-cache.stat().st_mtime>86400)
                root.after(2000,self.track)
        root.protocol('WM_DELETE_WINDOW',self.close);root.after(120,self.poll)
    def close(self):
        if self.running:
            self.stop.set();self.status.config(text='正在停止，待本次讀取結束即可關閉。');self.closing=True
        else:self.root.destroy()
    def update(self,i,n,t):self.q.put((i,n,t))
    def start(self,fn,desc,callback=None):
        if self.running:return
        self.stop.clear();self.running=True;self.callback=callback
        self.status.config(text=desc);self.progress.configure(value=0)
        def worker():
            try:self.q.put(('done',True,fn()))
            except Exception as exc:
                tr.write(ev.STORE/'studio-lab-error.txt',traceback.format_exc())
                self.q.put(('done',False,'未完成：'+str(exc)[:180]))
        threading.Thread(target=worker,daemon=True).start()
    def poll(self):
        while not self.q.empty():
            i,n,t=self.q.get()
            if i=='sources':
                if not self.running:self.refresh()
                continue
            if i=='done':
                self.running=False
                if getattr(self,'closing',False):self.root.destroy();return
                if not self.job:self.pick.configure(state='readonly');self.load()
                if n and self.callback:self.callback()
                self.progress.configure(value=100 if n else 0,maximum=100)
            else:self.progress.configure(value=i,maximum=n)
            self.status.config(text=t)
        self.root.after(120,self.poll)
    def train(self):self.start(lambda:tr.train(self.text,self.update,self.stop),'正在準備本機對戰…')
    def search(self):
        if self.running:return
        def discover():
            count=ev.search()
            worker.launch()
            self.q.put(('sources',True,''))
            return f'已核對 {count} 筆影片，正在背景處理新對局。' if count else '本次沒有找到可用的官方影片。'
        self.start(discover,'搜尋官方賽事影片…')
        self.pick.config(state='disabled')
    def track(self):
        if not self.running:
            cache=ev.STORE/'studio-vods.json'
            changed=cache.exists() and cache.stat().st_mtime_ns!=self.cache_time
            if changed or any(series.status(v).get('updated')!=row.get('updated') for v,row in self.states.items()):
                self.refresh()
        self.root.after(2200,self.track)
    def refresh(self):
        old=self.event.get('video')
        cache=ev.STORE/'studio-vods.json'
        self.cache_time=cache.stat().st_mtime_ns if cache.exists() else 0
        self.items=ev.library()
        self.states={x['video']:series.status(x['video']) for x in self.items if x['video']!=ev.VID}
        labels=[]
        for item in self.items:
            v=item['video']
            row=self.states.get(v,{})
            stage='休士頓推演' if v==ev.VID else row.get('stage','排隊中')
            if row.get('games'):
                stage=f"推演 {len(row['games'])} 局"
            labels.append(stage+'  ｜  '+item['title'])
        self.pick.configure(values=labels)
        if self.items:
            self.pick.current(next((i for i,x in enumerate(self.items) if x['video']==old),0))
        self.load()
    def path(self,e):return ev.LIB/(e['video']+'.dsr')
    def load(self):
        self.series.pack_forget()
        if not self.items:
            self.title.config(text='目前沒有可用賽事，正在搜尋官方來源。')
            self.playbtn.config(state='disabled');self.setup.config(state='disabled');return
        self.event=e=self.items[self.pick.current()]
        v=e['video']
        row=self.states.get(v,{})
        self.row=row
        for btn in self.games:btn.destroy()
        self.games=[]
        self.series.pack(fill='x',before=self.actions,pady=(0,8))
        if v==ev.VID:
            self.title.config(text='   對上   '.join(d['player']+'（'+event_decks.title(d)+'）' for d in e['decks']))
            self.detail.config(text='第一局採公開登記牌表。第二局假設 Pascal 將 3 張軟綿雀精換成 3 張噗嚕海月。起手和部分操作為推估。')
            self.heading.config(text='休士頓決賽  ·  兩局推演')
            self.summary.config(text='第一局 Pascal 先攻，第二局 Manuel 先攻。一鍵配置採賽前登記牌表。')
            count=2
        elif row.get('games') and series.complete(row):
            match=row['match']
            self.title.config(text='    對上    '.join(('' if d['player'].startswith(('A 方','B 方')) else 'AB'[i]+'  ')+d['player']+'（'+event_decks.title(d)+'）' for i,d in enumerate(match['pair'])))
            window=''
            if series.key(v)==v and match.get('end'):
                window=f"參考片段 {stamp(match['start'])} – {stamp(match['end'])}　"
            self.detail.config(text=window+(match['note'] or '使用公開賽事牌表。'))
            count=len(row['games'])
            self.heading.config(text=match['title']+'  ·  電腦推演')
            clues=len(set(x[2] for x in row['hits']))
            origin=f'參考轉播提及的 {clues} 種卡片。' if clues else '本場依雙方牌表推演。'
            self.summary.config(text=origin+'由電腦操作至兩勝，出牌、局數、勝負與勝率可能和實戰不同。')
        else:
            self.title.config(text=e['title'])
            self.detail.config(text='背景推演完成後即可播放。')
            self.heading.config(text='推演檔需重建' if row.get('games') else row.get('stage','等待自動推演'))
            self.summary.config(text=row.get('reason','正在準備牌組與對局資料。'))
            self.games.append(button(self.line,'重新辨識與推演',lambda:worker.launch(v),True))
            count=0
        if count:
            self.games=[button(self.line,'連播全場' if i==0 else f'第 {i} 局',lambda i=i:self.simulate(i),i==0) for i in range(count+1)]
        self.setup.config(state='normal' if count else 'disabled',text='一鍵配置推演牌組' if row.get('match',{}).get('note') else '一鍵配置雙方牌組')
        self.playbtn.config(state='normal',text='播放轉播紀錄' if self.path(e).exists() else '辨識轉播畫面')
    def simulate(self,k):
        if self.running:return
        try:
            if not self.pid or not re.fullmatch(r'\d+',self.pid):raise ValueError('請從遊戲的「對局回放」進入。')
            if self.event['video']==ev.VID:
                folder=tr.HERE/'Simulated'
                manifest=tr.read(folder/'houston.json',{})
                for i in ((1,2) if k==0 else (k,)):
                    p=folder/f'Houston-G{i}.yrpX'
                    if not p.is_file() or ev.hashlib.sha256(p.read_bytes()).hexdigest()!=manifest.get(str(i),{}).get('sha256'):
                        raise ValueError(f'第 {i} 局推演檔缺少或已變更。')
                signal={'houstonGame':k}
            else:
                if not series.complete(self.row):raise ValueError('推演檔已變更，請重新辨識。')
                games=[item['sha256'] for item in self.row['games']]
                signal={'games':games if not k else [games[k-1]]}
            event_decks.prepare(self.event,self.row,signal)
            tr.dump(tr.HERE/('play-'+self.pid+'.flag'),signal)
            self.running=True
            self.root.after(50,self.root.destroy)
        except Exception as err:messagebox.showwarning('無法播放推演',str(err),parent=self.root)
    def play(self):
        if self.running or not self.event:return
        e=self.event
        self.series.pack_forget()
        self.playbtn.config(state='disabled');self.pick.config(state='disabled')
        def prepare():
            if not self.pid:raise ValueError('請從遊戲的「對局回放」進入。')
            if not self.path(e).exists():
                ev.scan(e,None,self.update,self.stop)
                if not self.stop.is_set() and e['video']!=ev.VID:
                    worker.launch(e['video'])
            if self.stop.is_set():return '已取消'
            ev.launch(e,self.pid)
            return '已傳送至遊戲。'
        self.start(prepare,'準備決鬥場地與公開轉播資料…',lambda:self.root.after(50,self.root.destroy))
    def install(self):
        if self.running:return
        try:
            event=self.event
            if event.get('video')==ev.VID:
                event=dict(event,decks=[dict(d,series=event_decks.title(d)) for d in event['decks']])
            if self.row.get('games'):
                decks=[]
                for d in self.row['match']['pair']:
                    zones=tr.check((series.STORE/d['file']).read_text(encoding='utf-8-sig'))
                    cards=[(tag,qty,'',code) for tag,zone in zip(('main','extra','side'),zones) for code,qty in series.Counter(zone).items()]
                    decks.append(dict(d,series=event_decks.title(d),cards=cards))
                event=dict(event,decks=decks)
            messagebox.showinfo('已配置雙方牌組','\n'.join(ev.install(event))+'\n\n重新進入牌組編輯或建房選擇牌組。現行禁限可能不同。',parent=self.root)
        except Exception as exc:messagebox.showwarning('無法配置牌組',str(exc),parent=self.root)
def main():
    root=tk.Tk()
    job=None
    try:
        pid=None
        if len(sys.argv)>1 and re.fullmatch(r'watch-\d+',sys.argv[1]):pid=sys.argv[1][6:]
        elif len(sys.argv)>1:
            if not re.fullmatch(r'\d+-\d+',sys.argv[1]):raise ValueError('無效的訓練工作')
            job=tr.HERE/('job-'+sys.argv[1]+'.ydk')
        Lab(root,job,pid=pid)
        if job:job.unlink()
        root.mainloop()
    except Exception as err:
        tr.write(ev.STORE/'studio-lab-startup.txt',traceback.format_exc())
        messagebox.showerror('決鬥研習室',str(err),parent=root)
if __name__=='__main__':main()
