"""Public observation playback. Never synthesize unknown responses or ownership."""
import json,re,sqlite3,os,sys,time,webbrowser,subprocess,hashlib
from pathlib import Path
import studio_train as tr
from tournament_official import normalize
import tournament_selected as selected
G=tr.G
STORE=G.parent/'使用者資料'
CACHE=STORE/'FinalsCoverage'
LIB=G/'replay/StudioEvents'
VID='sEv6nz29_Xo'
OFFICIAL='ycs-houston-2025'
fix={'Memenoal Tecuhtlica – Combined Creation':'Mementoal Tecuhtlica - Combined Creation','Memenotlan Akihiron':'Mementotlan Akihiron','Mementotlan Schleepy':'Mementotlan Shleepy','Ryzxeal Duo Drive':'Ryzeal Duo Drive','Sky Strike Ace – Azalea':'Sky Striker Ace - Azalea'}
def cardnames():
    names={}
    for p in tr.databases()[:2]:
        with sqlite3.connect(p.as_uri()+'?mode=ro',uri=True) as db:
            for c,n in db.execute('select id,name from texts where name is not null'):
                key=normalize(n)
                if key not in names:names[key]=(n,str(c))
                elif names[key] and names[key][1]!=str(c):names[key]=None
    return {k:v for k,v in names.items() if v and len(k)>2}
def loadpair():
    e=tr.read(STORE/'tournament-index.json',{}).get('official_pairs',{}).get(OFFICIAL)
    if not e:return
    names=cardnames()
    for d in e['decks']:
        for c in d['cards']:
            if not str(c[-1]).isdigit():
                v=names.get(normalize(fix.get(c[2],c[2])))
                if v:c[2],c[3]=v
    return e
def ydk(d):
    zones={'main':[],'extra':[],'side':[]}
    for z,n,name,c in d['cards']:
        if not str(c).isdigit() or not 1<=n<=3:raise ValueError('尚未核對卡號：'+name)
        zones[z].extend([str(int(c))]*n)
    t=''.join(tag+'\n'+''.join(c+'\n' for c in z) for tag,z in zip(('#main','#extra','!side'),zones.values()))
    tr.check(t)
    return t
def install(e,folder=None):
    if not e.get('decks'):raise ValueError('這場比賽沒有雙方完整公開牌表。')
    dest=folder or G/'deck'
    dest.mkdir(exist_ok=True,parents=True)
    pairs=[('賽事-'+re.sub(r'[^\w -]','',d['player']+'-'+d['series'])[:52],ydk(d)) for d in e['decks']]
    result=[]
    for label,t in pairs:
        for i in range(1000):
            f=dest/(label+(f' ({i})' if i else '')+'.ydk')
            if f.exists():
                if f.read_text(encoding='utf-8-sig',errors='replace')!=t:continue
            else:
                with f.open('x',encoding='utf8') as w:w.write(t)
            result.append(f.stem);break
    if len(result)!=2:raise ValueError('無法配置雙方牌表')
    return result
def url(v):
    if not re.fullmatch(r'[A-Za-z0-9_-]{11}',v):raise ValueError('影片識別碼錯誤')
    return 'https://www.youtube.com/watch?v='+v
def search():
    result=tr.read(STORE/'studio-vods.json',{})
    hits=0
    for query in ['ytsearch5:Yu-Gi-Oh! YCS Finals Official Yu-Gi-Oh! TRADING CARD GAME','ytsearch5:遊戲王 官方 決賽 WCQ KONAMI','https://www.youtube.com/@OfficialYuGiOhTCG/streams']:
        info=selected.run_youtube(query,True)
        for m in info.get('entries') or []:
            if not m:continue
            v=m.get('id','')
            if not re.fullmatch(r'[A-Za-z0-9_-]{11}',v):continue
            if m.get('channel_id') not in selected.OFFICIAL:
                if m.get('channel_id') or query.startswith('ytsearch'):continue
                m=selected.run_youtube(url(v))
            if m.get('channel_id') not in selected.OFFICIAL:continue
            title=m.get('title','')
            if not re.search(r'YCS|WCQ|final|決賽|championship|決勝',title,re.I):continue
            result[v]=dict(video=v,title=title)
            hits+=1
    if hits:tr.dump(STORE/'studio-vods.json',result)
    return hits
def blank(t):
    return dict(t=t,slots=[None]*20,reveal=[None,None],lp=[None,None],mode='gap')
def save(e,rows,lib=None):
    if not rows:return
    v=e['video'];url(v)
    target=(lib or LIB)/(v+'.dsr')
    data=dict(schema='duelstudio-spectator-v1',source=v,event=e['title'],players=[d['player'] for d in e.get('decks',[])],observations=rows)
    tr.write(target,json.dumps(data,ensure_ascii=False,separators=(',',':')))
    return target
def launch(e,pid,dest=None):
    if not re.fullmatch(r'\d+',pid):raise ValueError('遊戲識別碼無效')
    doc=tr.read(LIB/(e['video']+'.dsr'),{})
    if doc.get('source')!=e['video']:raise ValueError('無法核對回放來源')
    players=[d['player'] for d in e.get('decks',[])] or ['轉播左側','轉播右側']
    decks=[tr.check(ydk(d))[:2] for d in e.get('decks',[])] or [[[],[]],[[],[]]]
    frames=[];last=None;seen={}
    for r in doc['observations']:
        sec=int(r['t'])
        slots=[-1 if not x else int(x['code']) if x.get('state')=='face' and x.get('code') else 0 for x in r['slots']]
        life=[int(v) if v is not None else -1 for v in r['lp']]
        cards=[]
        for j,x in enumerate(r['reveal']):
            if not x or not x.get('code'):continue
            c=int(x['code'])
            if sec-seen.get((j,c),-99)>10:cards.append([c,0] if not j else [0,c])
            seen[j,c]=sec
        if not cards and not any(x>=0 for x in slots) and life==[-1,-1]:
            last=None
            continue
        if not cards and last==(slots,life):continue
        for pair in cards or [[0,0]]:frames.append([sec,life,pair,slots])
        last=(slots,life)
    if not frames:raise ValueError('尚未辨識到可用畫面。')
    if len(frames)>20000:raise ValueError('影片過長，請選擇單場比賽。')
    tr.dump((dest or tr.HERE)/('play-'+pid+'.flag'),dict(title=e['title'],players=players,decks=decks,frames=frames))
    return len(frames)
def cached(e,lib=None):
    hd=tr.read(CACHE/'hd-recognition.json',{})
    hits={s['t']:s['confirmed_banner_candidates'] for s in hd.get('samples',[]) if s.get('confirmed_banner_candidates')} if hd.get('source')==url(VID) else {}
    frames=[]
    for f in sorted((CACHE/VID).glob('block-*.json')):
        b=tr.read(f,{})
        if b.get('video')!=VID:continue
        for x in b['samples']:
            row=blank(x['t'])
            if x.get('camera'):row.update(slots=x['slots'],lp=x['lp'],reveal=x['reveal'],mode='run')
            for a in hits.get(x['t'],[]):
                if a['confidence']>=.7 and a['name_similarity']>=.90 and any(str(int(c[-1]))==str(int(a['code'])) for c in e['decks'][a['side']]['cards'] if str(c[-1]).isdigit()):
                    row['reveal'][a['side']]=dict(a,state='face')
                    row['mode']='run'
            frames.append(row)
    if frames:return save(e,frames,lib)
def library():
    items=tr.read(STORE/'studio-vods.json',{})
    for p in LIB.glob('*.dsr'):
        if p.stem not in items:items[p.stem]=dict(video=p.stem,title=tr.read(p,{})['event'])
    e=loadpair()
    if e:
        m=dict(e,video=VID,title='2025 YCS Houston｜冠軍戰')
        if not (LIB/(VID+'.dsr')).exists():cached(m)
        items={VID:m,**{k:v for k,v in items.items() if k!=VID}}
    return list(items.values())
def video_source(e):
    import tournament_video_trial as trial
    meta=selected.run_youtube(url(e['video']))
    if meta.get('channel_id') not in selected.OFFICIAL or meta.get('id')!=e['video']:raise ValueError('官方影片暫時無法讀取，可改用本機影片。')
    sources=[m for m in meta.get('formats',[]) if m.get('height') and 360<=m['height']<=1080 and m.get('ext')=='mp4' and trial.media_host(m.get('url','')) and not m.get('has_drm')]
    if not sources:raise ValueError('沒有可讀取的畫質，請使用本機影片。')
    return max(sources,key=lambda m:m['height'])['url']
def scan(e,local,update,stop,lib=None):
    import cv2,studio_spectator as board,tournament_hd_benchmark as hd
    from spectator_reader import capture,Reader,RapidOCR
    v=e['video']
    src=local or video_source(e)
    cap=capture(src)
    try:
        fps=cap.get(cv2.CAP_PROP_FPS)
        if not 1<=fps<=120:raise ValueError('影片幀率不支援')
        duration=max(1,int(cap.get(cv2.CAP_PROP_FRAME_COUNT)/fps))
        known=bool(e.get('decks')) and not local
        if known:
            reader=board.Reader(e)
            pools=reader.raw.known
        else:
            reader=Reader.__new__(Reader)
            reader.ocr=RapidOCR(intra_op_num_threads=2,inter_op_num_threads=1)
            names=cardnames()
        rows=[];last=None;count=0
        for i in range(round(fps*duration)):
            if stop.is_set():return '已取消，未覆寫回放。'
            if not cap.grab():break
            if i%round(fps):continue
            ok,frame=cap.retrieve()
            if not ok:last=None;continue
            sec=round(i/fps,2)
            if known:
                row=reader.read(frame,sec)
                if row:
                    for a in hd.identify(frame,reader.raw,pools):
                        if a['code']:row['reveal'][a['side']]=dict(state='face',name=a['name'],code=a['code'])
            else:
                row=blank(sec)
                row['mode']='banner'
                for side,z in enumerate(hd.ZONES):
                    for text,conf in reader.text(hd.cut(frame,z),2,False):
                        k=normalize(text)
                        if len(k)>=6 and conf>=.86 and k in names:
                            n,c=names[k];row['reveal'][side]=dict(state='face',name=n,code=c);break
            check=board.confirm(last,row) if row else blank(sec)
            last=row
            if any(check['reveal']) or any(check['slots']):count+=1
            rows.append(check)
            if len(rows)%3==1:update(int(sec),duration,f'辨識 {int(sec)} / {duration} 秒　有畫面證據 {count} 格')
        if not count:raise ValueError('未辨識到連續兩秒的卡片或場面。原回放已保留。')
        if stop.is_set():return '已取消'
        if len(rows)<duration*.95:raise ValueError('影片讀取提前中斷，保留原回放。')
        # Keep independently verified observations when rescanning the same broadcast.
        old=tr.read((lib or LIB)/(v+'.dsr'),{}).get('observations',[])
        prev={round(x['t']):x for x in old}
        for r in rows:
            p=prev.get(round(r['t']))
            if not p:continue
            for field in ('slots','reveal','lp'):
                r[field]=[x if x is not None else y for x,y in zip(r[field],p[field])]
        save(e,rows,lib)
        return f'已建立觀戰回放，共 {len(rows)} 格，辨識到 {count} 格畫面證據。'
    finally:cap.release()
