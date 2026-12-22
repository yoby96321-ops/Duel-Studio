"""Resolve a featured matchup from public tournament data, captions or on-screen labels."""
import re
import subprocess
from collections import Counter
from urllib.parse import urlparse

import requests
from bs4 import BeautifulSoup
import studio_events as ev
import studio_train as tr
from auto_series import STORE, catalog, card_names, normalize

ALIASES = {
    'Ryzeal': ('雷熱渦爐','riseal','ryzeal','rise al'), 'Maliss': ('碼麗絲','malice','maliss'),
    'Yubel': ('尤貝爾','yubel','ubel','ubell'), 'Dracotail': ('星辰','draco tail','dracotail'),
    'Angelechy': ('angelechy','angelic e','angeliki','angelicy'),
    'Elfnote': ('elfnote','elf note'), 'Sky Striker': ('閃刀姬','sky striker','sky strikers'),
    'Mitsurugi': ('巳劍','mitsurugi'), 'Branded': ('烙印','branded'),
    'Snake-Eye': ('snake eye','snake eyes'), 'Kewl Tune': ('kewl tune','cool tune','killer june'),
    'Vanquish Soul': ('vanquish soul','vanquish souls'), 'Yummy': ('美味獸','yummy'),
    'Blue-Eyes': ('青眼白龍','blue eyes'), 'Labrynth': ('白銀城','labrynth','labyrinth'),
    'Blitzclique': ('雷盟','blitzclique','blitz click'), 'Fairy Tail': ('fairy tail',),
    'Exosister': ('驅魔修女','exosister'), 'Cyber Dragon': ('電子龍','cyber dragon'),
    'Blackwing': ('黑羽','blackwing'), 'Radiant Typhoon': ('radiant typhoon',),
}


def source(video):
    path=STORE/video/'source.json'
    cached=tr.read(path,{})
    if cached.get('id')==video and cached.get('lines'):
        return cached
    meta=ev.selected.run_youtube(ev.url(video))
    if meta.get('id')!=video or meta.get('channel_id') not in ev.selected.OFFICIAL:
        raise ValueError('官方影片暫時無法讀取，稍後重試')
    if meta.get('live_status') in ('is_live','is_upcoming') or not meta.get('duration'):
        raise ValueError('直播結束後自動重試')
    data={k:meta.get(k) for k in ('id','channel_id','description','duration','title','upload_date')}
    lines=[]
    for captions in (meta.get('subtitles') or {},meta.get('automatic_captions') or {}):
        choices=[k for k in captions if k.endswith('-orig')]+['en','zh-Hant','zh']
        for lang in dict.fromkeys(choices):
            url=next((f['url'] for f in captions.get(lang,[]) if f['ext']=='json3'),None)
            if not url or not (urlparse(url).hostname or '').endswith('.youtube.com'):
                continue
            try:
                reply=requests.get(url,timeout=15)
                reply.raise_for_status()
                for item in reply.json()['events']:
                    phrase=''.join(part.get('utf8','') for part in item.get('segs',[])).strip()
                    if phrase:
                        lines.append([int(item['tStartMs']/1000),phrase])
                if lines:
                    break
            except (KeyError,ValueError,requests.RequestException):
                continue
        if lines:
            break
    data['lines']=lines
    tr.dump(path,data)
    return data


def local_pair(video,data):
    index=tr.read(ev.STORE/'tournament-index.json',{})
    for official in index.get('official_pairs',{}).values():
        if official.get('video')!=video or len(official.get('decks',[]))!=2:
            continue
        result=[]
        for i,d in enumerate(official['decks']):
            filename=f'{video}-{i}.ydk'
            tr.write(STORE/filename,ev.ydk(d))
            result.append(dict(file=filename,player=d['player'],series=d['series'],source=official.get('index')))
        return dict(title='公開決賽牌表',start=official.get('final_offset',0),end=data['duration'],pair=result,note='')
    return None


def linked_pair(video,data):
    links=list(dict.fromkeys(re.findall(r'https://ygoprodeck\.com/deck/[a-zA-Z0-9_-]*\d+',data.get('description') or '')))
    if len(links)!=2:
        return None
    names=card_names()
    lookup={name:i for i,name in names.items()}
    pair=[]
    for i,link in enumerate(links):
        response=requests.get(link,timeout=12)
        response.raise_for_status()
        soup=BeautifulSoup(response.content,'html.parser')
        text=''
        for tag,zone in zip(('#main','#extra','!side'),('main','extra','side')):
            text+=tag+'\n'
            for img in soup.select('#'+zone+'_deck .ygodeckcard img[data-card]'):
                code=int(img['data-card'])
                if code not in names:
                    code=lookup.get(img.get('data-cardname'))
                if not code:
                    raise ValueError('牌表含卡庫尚未收錄的新卡')
                text+=str(code)+'\n'
        tr.check(text)
        filename=f'{video}-{i}.ydk'
        tr.write(STORE/filename,text)
        pair.append(dict(file=filename,source=link,player='AB'[i]+' 方',series=soup.title.get_text().split(' - ')[0][:34]))
    return dict(title='影片說明牌表',start=0,end=data['duration'],pair=pair,note='依影片說明的兩份牌表推演，座位為推估')


def references():
    refs={}
    for entry in catalog().values():
        if (STORE/entry['file']).exists():
            refs.setdefault(entry['series'],entry)
    for p in sorted((tr.G/'deck').glob('*.ydk')):
        if not (p.name.startswith('熱門OCG-') or re.match(r'^\d\d 專屬-',p.name)):
            continue
        for series,words in ALIASES.items():
            # A legacy local Ryzeal file and newer Blitzclique files share the same nickname.
            legacy_ryzeal=p.stem=='06 專屬-雷盟'
            if series in refs or not (any(w in p.stem for w in words) or (series=='Ryzeal' and legacy_ryzeal)):
                continue
            try:
                text=p.read_text(encoding='utf-8-sig')
                main,extra,_=tr.check(text)
                if series in ('Ryzeal','Blitzclique'):
                    db=card_names()
                    if sum(series in db.get(c,'') for c in set(main+extra))<3:
                        continue
            except (ValueError,OSError):
                continue
            name='reference-'+series+'.ydk'
            tr.write(STORE/name,text)
            refs[series]=dict(series=series,source=p.name,file=name)
    return refs


def observed_pair(video,refs):
    doc=tr.read(ev.LIB/(video+'.dsr'),{})
    if doc.get('source')!=video:
        return None
    pools={k:set(sum(tr.check((STORE/d['file']).read_text(encoding='utf8'))[:2],[]))
           for k,d in refs.items()}
    frequency=Counter(card for pool in pools.values() for card in pool)
    segments={}
    for row in doc.get('observations',[]):
        start=int(row['t']//1800)*1800
        sides=segments.setdefault(start,[set(),set()])
        for side,item in enumerate(row.get('reveal',[])[:2]):
            if item and str(item.get('code')).isdigit():
                sides[side].add(int(item['code']))
    for start,sides in reversed(list(segments.items())):
        pair=[]
        for cards in sides:
            scores=Counter({k:sum(1/frequency[c] for c in cards & pool) for k,pool in pools.items()})
            ranked=scores.most_common(2)
            if len(ranked)<2 or ranked[0][1]<1.5 or ranked[0][1]-ranked[1][1]<.6:
                break
            pair.append(dict(refs[ranked[0][0]],player='AB'[len(pair)]+' 方（參考）'))
        if len(pair)==2:
            return dict(title='畫面辨識對局',start=start,end=start+1800,pair=pair,
                        note='依畫面牌名比對參考牌表，左右位置為推估')


def identify(lines,duration,refs):
    # Score repeated archetype mentions in one segment, never across unrelated rounds.
    best=None
    speech=normalize(' '.join(text for _,text in lines))
    branded_mirror=re.search(r'both (?:players|duelists) (?:piloting|playing) (?:the )?branded.{0,160}draco ?tail',speech)
    for end in range(int(duration),0,-600):
        start=max(0,end-1500)
        text=' '.join(s for t,s in lines if start<=t<=end)
        words=' '+normalize(text)+' '
        counts=Counter()
        for series in refs:
            for term in ALIASES.get(series,(series,)):
                token=normalize(term)
                counts[series]+=words.count(' '+token+' ') if token else text.count(term)
        ranked=counts.most_common()
        if len(ranked)<2 or ranked[1][1]<3:
            continue
        # Radiant Typhoon Sky Striker is itself a common hybrid.
        if {k for k,n in ranked[:2]}=={'Radiant Typhoon','Sky Striker'}:
            continue
        pair=[dict(refs[k],player='AB'[i]+' 方（參考）') for i,(k,n) in enumerate(ranked[:2])]
        if {k for k,n in ranked[:2]}=={'Branded','Dracotail'}:
            if not branded_mirror or not (STORE/'reference-Branded-Dracotail.ydk').exists():
                continue
            for d in pair:
                if d['series']=='Dracotail':
                    d.update(series='Branded Dracotail',file='reference-Branded-Dracotail.ydk',
                             source='https://ygoprodeck.com/deck/617190')
        if len(ranked)>2 and ranked[2][1]>=ranked[1][1]*.85:
            continue
        quality=min(ranked[1][1],12)+min(ranked[0][1],15)/3
        if best is None or quality>best[0]:
            best=quality,dict(title='自動辨識對局',start=start,end=end,pair=pair,
                              note='依轉播提及的系列推估雙方，使用參考牌表')
    return best[1] if best else None


def screen_labels(video,duration):
    import cv2
    import numpy as np
    from rapidocr_onnxruntime import RapidOCR
    ocr=RapidOCR(intra_op_num_threads=2,inter_op_num_threads=1)
    src=ev.video_source({'video':video})
    for t in range(max(0,int(duration)-3000),int(duration)-30,240):
        try:
            r=subprocess.run(['ffmpeg','-loglevel','error','-ss',str(t),'-i',src,'-frames:v','1',
                              '-vf','scale=960:-2','-f','image2pipe','-vcodec','mjpeg','pipe:1'],
                              capture_output=True,timeout=12,creationflags=subprocess.CREATE_NO_WINDOW)
        except (OSError,subprocess.TimeoutExpired):
            continue
        if not r.stdout:
            continue
        frame=cv2.imdecode(np.frombuffer(r.stdout,dtype=np.uint8),cv2.IMREAD_COLOR)
        if frame is not None:
            rows,_=ocr(frame)
            yield t,' '.join(text for _,text,confidence in rows or [] if confidence>.84)


def discover(video):
    refs=references()
    observed=observed_pair(video,refs)
    if observed:
        return observed
    data=source(video)
    match=local_pair(video,data) or linked_pair(video,data)
    if match:
        return match
    duration=data['duration']
    match=identify(data['lines'],duration,refs)
    if not match:
        labels=list(screen_labels(video,duration))
        match=identify(labels,duration,refs)
    if not match:
        raise ValueError('尚未辨識出兩副可用牌組，等待牌表或轉播資料')
    return match
