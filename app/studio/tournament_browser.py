"""Public OCG event/placement collection and native tournament browser export."""
from concurrent.futures import ThreadPoolExecutor
from datetime import date, datetime
import json, re
from hashlib import sha256
from tournament_selected import key as event_key
from urllib.parse import urlsplit

BASE = "https://ygo.iwantcard.tw"
NUXT = re.compile(r'<script\b[^>]+\bid="__NUXT_DATA__"[^>]*>(.*?)</script>', re.S)
ZONES = {"main": "主牌", "extra": "額外牌組", "side": "備牌"}
# KONAMI official CID -> exact local Project Ignis data/script entry.
LOCAL_CODES = {"KONAMI-CID-23585": "100459021"}

def clean(value, cap=240):
    return ' '.join(str(value or '').split())[:cap]

def day(value):
    return date.fromisoformat(value.replace('/', '-')).isoformat()

def page(body, key):
    match = NUXT.search(body.decode('utf-8'))
    if not match:
        raise ValueError("未找到公開牌組資料")
    values = json.loads(match[1])
    def decode(i, depth=0):
        if depth > 15: return None
        if type(i) is not int: raise ValueError("無效資料索引")
        if i < 0: return None
        if i >= len(values): raise ValueError("無效資料索引")
        value = values[i]
        if isinstance(value, dict):
            return {k: decode(v, depth+1) for k,v in value.items()}
        if isinstance(value, list):
            if value and isinstance(value[0], str):
                return decode(value[1], depth+1) if value[0] in ('Reactive','ShallowReactive','Ref') and len(value)==2 else None
            return [decode(v, depth+1) for v in value]
        return value
    # Only decode the requested record, not unrelated page state.
    root = values[values[0][1]]
    data = values[values[root['data']][1]]
    result = decode(data[key])
    if result['code'] != 200: raise ValueError("公開資料讀取失敗")
    return result['data']

def metadata(row):
    i, rank = row['id'], row['placement']
    if (row['gameId'] != 1 or row['kind'] != 2 or type(i) is not int or i <= 0
        or type(rank) is not int or rank <= 0):
        raise ValueError("非公開上位牌組")
    title = clean(row['title'])
    if not title: raise ValueError("賽事未命名")
    return dict(id=i, rank=rank, title=title, day=day(row['competitionDate']),
                series=clean(row['seriesTitle'],80) or '未標系列',
                env=clean(row['environment'],24), players=int(row.get('playerCount',0) or 0))

def construction(body, index):
    row = page(body, f"deck-{index['id']}")
    meta = metadata(row)
    if any(meta[k]!=index[k] for k in ('id','title','day','rank')) or row.get('isPublic') is not True:
        raise ValueError("構築與公開名次不一致")
    totals = dict.fromkeys(ZONES,0)
    cards = []
    for card in row['cards']:
        zone = card['zone']
        copies = card['copies']
        name, sn = clean(card['title'],140), clean(card['sn'],32)
        if zone not in ZONES or type(copies) is not int or not 1<=copies<=3 or not name or not re.fullmatch(r'(?:[0-9]{1,8}|KONAMI-CID-[0-9]{1,8})',sn):
            raise ValueError("卡名、卡號或張數不完整")
        totals[zone] += copies
        cards.append([zone,copies,name,sn.zfill(8) if sn.isdecimal() else sn])
    if not (40<=totals['main']<=60 and totals['extra']<=15 and totals['side']<=15):
        raise ValueError("構築張數不完整")
    return cards

def collect(fetch, old):
    records = page(fetch(BASE+'/decks/list', 2*1024*1024), 'deck-list-desktop')['list']
    fresh = {}
    for row in records[:24]:
        try:
            r = metadata(row)
            fresh[r['id']] = r
        except (ValueError,KeyError,TypeError,AttributeError): continue
    if not fresh: raise ValueError('沒有可讀取的上位牌組')
    def detail(row):
        k = str(row['id'])
        try:
            row['cards'] = construction(fetch(f"{BASE}/decks/{k}", 2*1024*1024),row)
        except (OSError,ValueError,KeyError,TypeError,IndexError,AttributeError):
            prior = old.get(k,{})
            if all(prior.get(f)==row[f] for f in ('title','day','rank')):
                row['cards'] = prior.get('cards',[])
        return k,row
    with ThreadPoolExecutor(max_workers=4) as pool:
        found = {**old,**dict(pool.map(detail, fresh.values()))}
    ordered = sorted(found.items(),key=lambda p:(p[1]['day'],p[1]['id']),reverse=True)
    return dict(ordered[:300])

def lines(state, root):
    from tournament_sync import TZ
    import time
    grouped = {}
    def entry(title,when):
        return grouped.setdefault((title,when), {'sources':set(),'decks':[],'replays':[],'spectator':''})
    for r in state.get('events',{}).values():
        entry(r['title'],r['day'])['sources'].add('KONAMI 賽程')
    for r in state.get('coverage_events',{}).values():
        entry(r['title'],r['day'])['sources'].add('KONAMI 官方轉播')
    for r in state.get('deck_index',{}).values():
        e=entry(r['title'],r['day'])
        e['sources'].add('iCard 上位構築')
        e['decks'].append(r)
    for pair in state.get('official_pairs',{}).values():
        e=entry(pair['title'],pair['day'])
        e['sources'].add('KONAMI 官方決賽配對與牌表')
        e['decks'].extend(pair['decks'])
        proof=state.get('qualified_finals',{}).get(event_key(pair['title'],pair['day']),{})
        if (proof.get('id')==pair.get('video') and proof.get('checked',0)>time.time()-86400
            and proof.get('players')==[d['player'] for d in pair['decks']]
            and len(pair['decks'])==2 and all(d.get('cards') for d in pair['decks'])):
            e['final_decks']=pair['decks']
            e['sources'].add('已核對冠軍戰影片')
        if pair.get('video') and pair.get('profile')=='ycs-houston-2025': e['spectator']=pair['profile']
    for digest,name in state.get('imported',{}).items():
        if not re.fullmatch(r'[0-9a-f]{64}',digest) or not re.fullmatch(r'[^\\/:*?"<>|\x00-\x1f]+\.yrp',name):
            continue
        path=root/'replay'/'Tournament'/name
        if not path.is_file(): continue
        try:
            if path.stat().st_size>16*1024*1024 or sha256(path.read_bytes()).hexdigest()!=digest: continue
            m=json.loads(path.with_suffix('.json').read_text(encoding='utf-8'))
            stamp=datetime.fromisoformat(m['start_at'])
            if (stamp.utcoffset() is None or m['sha256'].lower()!=digest or m['file']!=name
                or m.get('completed') is not True): continue
            from tournament_analysis import verify_classic
            verify_classic(path.read_bytes())
            a,b,title=[clean(m[k]) for k in ('deck_a','deck_b','event')]
            if not(a and b and title): continue
        except (OSError,ValueError,KeyError,TypeError,AttributeError): continue
        tw=stamp.astimezone(TZ)
        e=entry(title,tw.date().isoformat())
        e['sources'].add('已驗證原始回放')
        e['replays'].append((tw.strftime('%H:%M'),a,b,name))
    for (title,when),e in sorted(grouped.items(),key=lambda item:(item[0][1],item[0][0]),reverse=True):
        if 'final_decks' not in e: continue
        k=event_key(title,when)
        yield ('E',when,title,'、'.join(sorted(e['sources'])),k)
        status='已找到冠軍戰影片與雙方牌表；尚未產生可播放的 .yrp。'
        if status: yield ('T',status)
        if e['spectator']: yield ('S',e['spectator'])
        for d in sorted(e['final_decks'],key=lambda r:(r['rank'],r['id'])):
            rank={1:'冠軍',2:'亞軍'}.get(d['rank'],f"第 {d['rank']} 名")
            label=d.get('player',rank)
            yield ('D',label,d['series'],d['env'],str(d['id']))
            cards = d.get('cards',[])
            for zone,zh in ZONES.items():
                selected=[x for x in cards if x[0]==zone]
                if not cards: break
                yield ('C',f"〈{zh}｜{sum(x[1] for x in selected)} 張〉")
                for _,n,card,sn in selected:
                    yield ('C',f"×{n}  {card}  [{sn}]")
                    yield ('X',zone,str(n),LOCAL_CODES.get(sn,sn),card)
        for when,a,b,name in sorted(e['replays']):
            yield ('R',f"{when}｜{a} vs {b}",name)

def report(state,root,messages):
    rows=list(lines(state,root))
    events=sum(r[0]=='E' for r in rows)
    decks=sum(r[0]=='D' for r in rows)
    matches=sum(r[0]=='R' for r in rows)
    updated=clean(state.get('deck_updated','未同步'),16).replace('T',' ')
    header=f"符合條件賽事 {events} 筆｜冠軍戰影片與雙方牌表已核對｜可觀戰 .yrp {matches} 場" if events else "符合條件賽事 0 筆｜目前沒有同時核對到冠軍戰影片與雙方牌表的賽事。"
    if messages: header += '\n'+clean(messages[0],110)
    return [header]+['\t'.join(clean(x,300) for x in row) for row in rows]
