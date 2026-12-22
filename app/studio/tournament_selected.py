"""Selection-key, title matching, focused deck refresh and official VOD discovery."""
from datetime import date,datetime
from hashlib import sha256
import json,re,subprocess,sys,time,unicodedata

OFFICIAL={'UCf3GiS2K8HEdnM-8w4suwRA','UC8uDq60PstVf56UwH6qfMAA'}
SOURCE_EVENTS=(
    dict(title='遊戲王 WCQ 2026 亞洲決賽',day='2026-06-27',
         url='https://www.yugioh-card.com/asia/zh/event/yu-gi-oh-world-championship-qualifier-asia/',
         candidates=['iqudyf9JVh0','Y6d-qXON6gI','7Uj_u_j_uHA']),
)
def key(title,day):
    return sha256((day+'\0'+title).encode('utf8')).hexdigest()[:24]
def add_sources(state):
    by=state.setdefault('coverage_events',{})
    for e in SOURCE_EVENTS: by[key(e['title'],e['day'])]=e
def select(state,k):
    if not re.fullmatch(r'[0-9a-f]{24}',k): return None
    for name in ('events','deck_index','official_pairs','coverage_events'):
        for r in state.get(name,{}).values():
            if key(r['title'],r['day'])==k: return r
    return None
def normalized(s):
    s=unicodedata.normalize('NFKC',str(s)).casefold()
    return re.sub(r'[^a-z0-9\u4e00-\u9fff]+',' ',s).strip()
def title_match(event,meta):
    if meta.get('channel_id') not in OFFICIAL or not re.fullmatch(r'[A-Za-z0-9_-]{11}',meta.get('id','')):
        return False
    name=normalized(event['title'])
    vid=normalized(meta.get('title',''))
    if any(x in vid and x not in name for x in ('master duel','rush duel','duel links','speed duel','genesys','マスターデュエル')):
        return False
    try:
        pub=datetime.strptime(meta.get('upload_date',''),'%Y%m%d').date()
        when=date.fromisoformat(event['day'])
        if abs((pub-when).days)>14: return False
    except ValueError:
        # A candidate without a reliable publish date must at least state the year in its title.
        if event['day'][:4] not in vid:return False
    if 'houston' in name and 'ycs' in name: return 'ycs' in vid and 'houston' in vid
    if ('台北' in name or 'taipei' in name) and ('yot' in name or 'open tournament' in name):
        return ('台北' in vid or 'taipei' in vid) and ('yot' in vid or 'open tournament' in vid)
    if 'wcq' in name and ('亞洲' in name or 'asia' in name):
        return 'wcq' in vid and ('亞洲' in vid or 'asia' in vid) and ('決賽' in vid or 'final' in vid)
    words=set(name.split())-{'yu','gi','oh','konami','ocg','tcg','yu gi oh','cup',event['day'][:4]}
    words={x for x in words if len(x)>=3}
    return bool(words) and all(x in vid for x in words)
def run_youtube(query,flat=False):
    cmd=[sys.executable,'-m','yt_dlp','--ignore-config','--skip-download','--no-warnings',
         '--socket-timeout','7','--extractor-retries','0','--retries','0','--dump-single-json']
    cmd+=['--flat-playlist','--playlist-end','5'] if flat else ['--no-playlist']
    try:
        r=subprocess.run(cmd+[query],stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,
                         encoding='utf-8',timeout=24,check=True)
        return json.loads(r.stdout)
    except (OSError,ValueError,subprocess.SubprocessError): return {}
def resolve_video(event):
    queue=[]
    for k in ([event.get('video')] if event.get('video') else [])+event.get('candidates',[]):
        if k and re.fullmatch(r'[A-Za-z0-9_-]{11}',k) and k not in queue:queue.append(k)
    if not queue:
        q=event['title'][:90]+(' 決勝 決賽 finals' if event.get('rank')==1 else ' KONAMI')
        found=run_youtube('ytsearch5:'+q,True)
        for v in found.get('entries') or []:
            if not isinstance(v,dict) or v.get('channel_id') not in OFFICIAL: continue
            i=v.get('id','')
            if re.fullmatch(r'[A-Za-z0-9_-]{11}',i) and i not in queue:queue.append(i)
    for i in queue[:4]:
        public=run_youtube('https://www.youtube.com/watch?v='+i)
        if title_match(event,public):
            return {'id':i,'title':public['title'],'channel':public.get('channel'),
                    'duration':public.get('duration'),'url':'https://www.youtube.com/watch?v='+i}
    return None
def validate_final_video(row,fetch):
    from urllib.parse import urlencode
    import tournament_official as official
    source=row.get('final_coverage','')
    video=row.get('video','')
    offset=row.get('final_offset')
    if not source.startswith(official.BASE+'/') or not re.fullmatch(r'[A-Za-z0-9_-]{11}',video):
        return None
    if type(offset) is not int or offset<0: return None
    refs=row.get('references',{})
    if not all(refs.get(k,'').startswith(official.BASE+'/') for k in ('pair','decks')): return None
    decks=row.get('decks',[])
    if len(decks)!=2 or len({official.normalize(d.get('player','')) for d in decks})!=2 or not all(d.get('player') and d.get('cards') for d in decks): return None
    notice=official.article(fetch(source,1400000))
    # A day stream is evidence only when the publisher explicitly says its coverage includes the finals.
    plain=' '.join(notice.stripped_strings)
    if not re.search(r'\bfinals?\b',plain,re.I): return None
    link='https://www.youtube.com/watch?v='+video
    oembed='https://www.youtube.com/oembed?'+urlencode({'url':link,'format':'json'})
    meta=json.loads(fetch(oembed,32000))
    known={'https://www.youtube.com/@OfficialYuGiOhTCG':'UC8uDq60PstVf56UwH6qfMAA',
           'https://www.youtube.com/c/OfficialYuGiOhTCG':'UC8uDq60PstVf56UwH6qfMAA',
           'https://www.youtube.com/user/OfficialYuGiOhTCG':'UC8uDq60PstVf56UwH6qfMAA'}
    if meta.get('type')!='video' or not title_match(row,{'id':video,'title':meta.get('title',''),
           'channel_id':known.get(meta.get('author_url','')),'upload_date':row['day'].replace('-','')}): return None
    return {'id':video,'title':meta['title'],'url':link+'&t='+str(offset),
            'players':[d['player'] for d in decks],'checked':time.time()}

def refresh_eligibility(state,fetch,probe=resolve_video):
    from concurrent.futures import ThreadPoolExecutor
    now=time.time()
    qualified=state.setdefault('qualified_finals',{})
    pairs=state.get('official_pairs',{})
    for current in pairs.values():
        k=key(current['title'],current['day'])
        old=qualified.get(k,{})
        if old.get('checked',0)>now-3600: continue
        try:
            result=validate_final_video(current,fetch)
        except (OSError,ValueError,KeyError,TypeError):
            result=None
        if result: qualified[k]=result
        elif old.get('checked',0)<now-86400: qualified.pop(k,None)
    leads=state.setdefault('champion_video_leads',{})
    champs={key(d['title'],d['day']):d for d in state.get('deck_index',{}).values()
            if d.get('rank')==1 and d.get('cards')}
    eligible=[(k,d) for k,d in champs.items() if leads.get(k,{}).get('checked',0)<now-86400]
    eligible.sort(key=lambda item:(leads.get(item[0],{}).get('checked',0),-int(item[1]['day'].replace('-',''))))
    def inspect(item):
        k,d=item
        return k,{'checked':now,'candidate':probe(d),'deck_id':d['id']}
    with ThreadPoolExecutor(max_workers=3) as pool:
        leads.update(pool.map(inspect,eligible[:3]))
    state['champion_video_leads']={k:v for k,v in leads.items() if k in champs}
    # A search hit by itself is never a verified championship match.

def focused_decks(root,state,k,fetch):
    import tournament_browser as tb
    import tournament_official as official
    e=select(state,k)
    if not e:return '未找到所選賽事。'
    combined=state.setdefault('deck_index',{})
    good=0
    for i,r in list(combined.items()):
        if key(r['title'],r['day'])!=k: continue
        try:
            cards=tb.construction(fetch(f'{tb.BASE}/decks/{int(i)}',2*1024*1024),r)
            r['cards']=cards
        except (ValueError,OSError,KeyError,TypeError,IndexError,AttributeError):
            pass
        good+=bool(r.get('cards'))
    if not good and e.get('profile'):
        state['official_pairs']=official.sync_official(root,fetch,state.get('official_pairs',{}))
    if not good and not e.get('profile'):
        try:
            state['deck_index']=tb.collect(fetch,combined)
        except (OSError,ValueError,KeyError,TypeError,IndexError):
            pass
    return ''
def focused_video(root,state,k):
    match=select(state,k)
    if not match:return '沒有可核對的賽事來源。'
    proof=state.get('qualified_finals',{}).get(k,{})
    if proof.get('checked',0)>time.time()-86400:
        return '已找到冠軍戰影片與雙方牌表；尚未產生可播放的 .yrp。'
    old=state.setdefault('watch_requests',{}).get(k,{})
    if old.get('checked',0)+180>time.time():return old.get('status','')
    proposal=resolve_video(match)
    if proposal is None:
        status='未找到可讀取且能核對到同一場的官方影片；沒有產生回放。'
    elif match.get('profile')!='ycs-houston-2025':
        status='已找到同一賽事的官方轉播，但尚未驗證這個攝影版面的牌位辨識；沒有產生回放。'
    else:
        status='已核對官方影片，背景辨識會逐段比對；未完成的盤面不列為整場回放。'
    info={'status':status,'checked':time.time(),'video':proposal}
    s=state['watch_requests']
    s[k]=info
    for oldkey in sorted(s,key=lambda name:s[name]['checked'])[:-150]: del s[oldkey]
    return status
