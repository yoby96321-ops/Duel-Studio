"""Best-of-three engine simulations. Every match records its evidence and substitutions."""
import concurrent.futures
import hashlib
import re
import sqlite3
import time
from collections import Counter
from functools import lru_cache

import auto_engine as engine
import studio_events as ev
import studio_train as tr

STORE, OUTPUT = engine.STORE,engine.OUTPUT
# A reviewed match window within each long broadcast. No duel responses are scripted.
FEATURES = {
    'kDbaKMFi5ac': ('奧蘭多｜Advanced 決賽',35463,36850,743571,743575,''),
    'uuYGoycBhVo': ('奧蘭多｜Genesys 決賽',31917,34480,743621,743623,''),
    'D7VfojIHSM4': ('奧蘭多｜Advanced 八強',26300,27780,743571,743582,''),
    '7CYKVPsBJi0': ('奧蘭多｜Advanced 第九輪',40200,42898,743637,743581,''),
    'uzv0Qh6JjSY': ('奧蘭多｜加播對局',19056,20200,743571,743637,'雙方依解說採同系列參考牌表'),
    'qBvVfYghfm4': ('2024 亞洲決賽',30707,34000,510601,510604,''),
    'E1PEzPhJ8bs': ('2025 亞洲決賽',33000,36100,617027,617155,''),
    '7Uj_u_j_uHA': ('2026 亞洲決賽',1889,5700,719247,718936,'A 方採同賽事四強的 Kewl Tune 參考牌表'),
    'ACyH2YQw6J4': ('2026 亞洲決賽',0,0,719247,718936,'A 方採同賽事四強的 Kewl Tune 參考牌表'),
}
MIRROR = {'ACyH2YQw6J4':'7Uj_u_j_uHA'}


def key(video):
    ev.url(video)
    return MIRROR.get(video,video)


def status(video):
    v=key(video)
    return tr.read(STORE/v/'status.json',{})


def record(v,stage,**details):
    tr.dump(STORE/v/'status.json',dict(updated=time.time(),stage=stage,**details))


@lru_cache(maxsize=1)
def card_names():
    names={}
    for p in tr.databases():
        with sqlite3.connect(p.as_uri()+'?mode=ro',uri=True) as db:
            names.update(db.execute('select id,name from texts'))
    return names


def catalog():
    refs={}
    for p in sorted(STORE.glob('list-*.json')):
        for path,labels in tr.read(p,[]):
            if len(labels)<4:
                continue
            code=path.rsplit('-',1)[-1]
            if not code.isdigit():
                continue
            refs[int(code)] = dict(player=labels[-3].strip(), series=labels[-2].strip(),
                                   source='https://ygoprodeck.com'+path,file=code+'.ydk')
    return refs


def profile(v):
    title,start,end,a,b,note=FEATURES[v]
    refs=catalog()
    pair=[refs[a].copy(),refs[b].copy()]
    if a==719247:
        pair[0]['player']='Wang Chia Ching（參考）'
    if v=='uzv0Qh6JjSY':
        for i,d in enumerate(pair):
            d['player']='AB'[i]+' 方（參考）'
    return dict(title=title,start=start,end=end,pair=pair,note=note)


def normalize(text):
    return ' '.join(re.findall(r'[a-z0-9]+', text.casefold()))


def clues(v,match,decks):
    src=tr.read(STORE/v/'source.json',{})
    lines=[(t,normalize(s)) for t,s in src.get('lines',[]) if match['start']<=t<=match['end']]
    names=card_names()
    hits=[]
    for side,(main,extra,_) in enumerate(decks):
        for code in set(main+extra)-set(decks[1-side][0]+decks[1-side][1]):
            label=normalize(names.get(code,''))
            if len(label)<7 or ' ' not in label:
                continue
            for (t,s),(_,after) in zip(lines,lines[1:]):
                if ' '+label+' ' in ' '+s+' '+after+' ':
                    hits.append([t,side,code])
                    break
    doc=tr.read(ev.LIB/(v+'.dsr'),{})
    if doc.get('source')==v:
        for row in doc.get('observations',[]):
            if not match['start']<=row['t']<=match['end']:
                continue
            for banner in row.get('reveal',[]):
                if not banner or not str(banner.get('code')).isdigit():
                    continue
                code=int(banner['code'])
                seats=[i for i,(m,x,_) in enumerate(decks) if code in m+x]
                if len(seats)==1:
                    hits.append([row['t'],seats[0],code])
    return sorted(hits)


def score(info,hits):
    sequence=info['actions']
    seen=set()
    ordered=0
    pos=0
    for _,i,c in hits:
        if (i,c) in seen:
            continue
        seen.add((i,c))
        if [i,c] in sequence[pos:]:
            pos=sequence.index([i,c],pos)+1
            ordered+=1
    info['matched']=sum([i,c] in sequence for i,c in seen)
    return ordered*2+info['matched']


def generate(v,match):
    decks=[tr.check((STORE/d['file']).read_text(encoding='utf-8-sig')) for d in match['pair']]
    hits=clues(v,match,decks)
    wins=[0,0]
    games=[]
    first=hits[0][1] if hits else 0
    while max(wins)<2:
        game=len(games)+1
        best=None
        record(v,'正在推演第 %d 局'%game,match=match)
        errors=[]
        for attempt in range(4):
            hints=[[c for _,side,c in hits if side==i] for i in range(2)]
            try:
                blob,info=engine.play(v,game,attempt,decks,first,hints)
            except (OSError,RuntimeError,ValueError) as exc:
                errors.append(str(exc))
                continue
            quality=score(info,hits)
            if best is None or quality>best[0]:
                best=quality,blob,info
            if not hits or info['matched']==len(set((i,c) for t,i,c in hits)) or attempt>=1:
                break
        if not best:
            raise ValueError('、'.join(dict.fromkeys(errors)))
        _,blob,info=best
        filename=info['sha256']+'.yrpX'
        temp=OUTPUT/(filename+'.tmp')
        temp.write_bytes(blob)
        temp.replace(OUTPUT/filename)
        wins[info['winner']]+=1
        first=1-info['winner']
        games.append(info)
    record(v,'可播放',match=match,games=games,hits=hits,wins=wins)


def complete(row):
    if not row.get('games'):
        return False
    for item in row['games']:
        digest=item['sha256']
        if not re.fullmatch('[a-f0-9]{64}',digest):
            return False
        p=OUTPUT/(digest+'.yrpX')
        if not p.is_file() or hashlib.sha256(p.read_bytes()).hexdigest()!=digest:
            return False
    return True


def process(v):
    try:
        with tr.exclusive('series-'+v):
            if complete(status(v)):
                return
            try:
                if v in FEATURES:
                    match=profile(v)
                else:
                    from auto_discovery import discover
                    record(v,'正在辨識選手與牌組')
                    match=discover(v)
                generate(v,match)
            except Exception as exc:
                reason=str(exc)[:150] if isinstance(exc,(RuntimeError,ValueError)) else '來源暫時無法使用，稍後重試'
                record(v,'待補資料',reason=reason)
    except ValueError:
        return


if __name__=='__main__':
    with concurrent.futures.ThreadPoolExecutor(3) as pool:
        for f in concurrent.futures.as_completed([pool.submit(process,v) for v in FEATURES if v not in MIRROR]):
            f.result()
