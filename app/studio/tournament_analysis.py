"""Discover public KONAMI events; import only verified native organizer replays."""
from datetime import datetime, timedelta, timezone
from html import unescape
from hashlib import sha256
import json, os, re, struct, tempfile
from pathlib import Path
from urllib.parse import urljoin, urlsplit
from urllib.request import Request, urlopen, build_opener, HTTPRedirectHandler
from study import Cursor, content, replay_packets
import tournament_browser
import tournament_official
import tournament_selected

OFFICIAL = 'https://www.yugioh-card.com/asia/zh/events/'
TZ = timezone(timedelta(hours=8))
LIMIT = 16*1024*1024
MATCH_SAFE = re.compile(r'[\\/:*?"<>|\x00-\x1f]')
CARD = re.compile(r'<a\b[^>]*\bhref="([^"]+)"[^>]*>\s*<div[^>]*>\s*<h3\b[^>]*>(.*?)</h3>\s*<p\b[^>]*>(.*?)</p>',re.I|re.S)
TAG = re.compile(r'<[^>]*>')

def text(x):
    if not isinstance(x,str): raise ValueError('必須是文字')
    return ' '.join(unescape(TAG.sub('',x)).split())

def host(url):
    u=urlsplit(url)
    if u.scheme!='https' or not u.hostname or u.username or u.password or u.port not in (None,443):
        raise ValueError('僅接受已設定主辦方的 HTTPS 來源')
    return u.hostname.lower()

def get(url, limit, timeout=10):
    origin=host(url)
    class SameHost(HTTPRedirectHandler):
        def redirect_request(self, req, fp, code, msg, headers, newurl):
            if host(newurl)!=origin: raise ValueError('下載跳到未設定的網站')
            return super().redirect_request(req,fp,code,msg,headers,newurl)
    with build_opener(SameHost()).open(Request(url,headers={'User-Agent':'DuelStudio/1.0 (public event index)'}),timeout=timeout) as r:
        body=r.read(limit+1)
    if len(body)>limit: raise ValueError('檔案超出大小限制')
    return body

def events(page):
    out={}
    for link,title,date in CARD.findall(page):
        link=urljoin(OFFICIAL,link)
        u=urlsplit(link)
        if u.hostname!='www.yugioh-card.com' or not u.path.startswith('/asia/zh/event/') or not text(title):
            continue
        try: day=datetime.strptime(text(date),'%d %B %Y').date().isoformat()
        except ValueError: continue
        out[link]={'title':text(title),'day':day,'url':link}
    if not out: raise ValueError('官方頁格式變更或未列出賽事')
    return out

def atomic(dst,body):
    dst.parent.mkdir(parents=True,exist_ok=True)
    fd,tmp=tempfile.mkstemp(dir=dst.parent,suffix='.pending')
    try:
        with os.fdopen(fd,'wb') as f: f.write(body)
        os.replace(tmp,dst)
    finally:
        if os.path.exists(tmp): os.unlink(tmp)

def load(path,default):
    if not path.exists(): return default
    return json.loads(path.read_text(encoding='utf-8'))

def filename(item, ext=".yrpX"):
    event,a,b=[text(item[k]) for k in ('event','deck_a','deck_b')]
    when=datetime.fromisoformat(item['start_at'])
    if not (event and a and b and when.utcoffset() is not None):
        raise ValueError('缺少賽事名稱、已確認的雙方牌組，或帶時區的比賽時間')
    def safe(s,cap): return MATCH_SAFE.sub('_',s).strip(' .')[:cap]
    return f"{safe(event,55)} - {when.astimezone(TZ):%Y%m%d-%H%M%S} - {safe(a,44)} vs {safe(b,44)}{ext}"

def verify_replay(blob):
    flag,_,body=content(blob)
    if flag & (8|64): raise ValueError('單人練習或測試回放')
    c=Cursor(body)
    for _ in range(2):
        n=c.int(4) if flag&32 else (2 if flag&2 else 1)
        if n!=1: raise ValueError('目前只接受一對一回放')
        c.pop(40*n)
    c.pop(8 if flag&256 else 4)
    starts=turns=wins=actions=0
    for op,p in replay_packets(c):
        if op==4: starts+=1
        if op==40: turns+=1
        if op in (50,54,60,62,64,70): actions+=1
        if op==5 and len(p)==2 and p[0] in (0,1,2): wins+=1
    if starts!=1 or turns<1 or actions<1 or wins!=1:
        raise ValueError('回放缺少開局、動作或完賽事件')

def verify_classic(blob):
    if len(blob)<72 or blob[:4]!=b'yrp1': raise ValueError('不是原生 .yrp')
    bits=struct.unpack_from('<I',blob,8)[0]
    if not bits&0x200 or bits&(2|8|64) or struct.unpack_from('<Q',blob,32)[0]!=1:
        raise ValueError('非目前 EDOPro 支援的一對一 .yrp')
    flag,_,body=content(b'yrpX'+blob[4:])
    cur=Cursor(body)
    for _ in range(2):
        if flag&32 and cur.int(4)!=1: raise ValueError('非一對一回放')
        name=cur.pop(40).decode('utf-16-le').split(chr(0),1)[0]
        if not name.strip(): raise ValueError('回放參賽者資料不完整')
    lp,hand,draw=(cur.int(4) for _ in range(3))
    if not (1<=lp<=1000000 and 0<=hand<=60 and 0<=draw<=60):
        raise ValueError('起始設定超出合理範圍')
    cur.pop(8 if flag&256 else 4)
    for _ in range(2):
        main=cur.int(4)
        if not 1<=main<=60: raise ValueError('主牌張數不支援')
        cur.pop(main*4)
        extra=cur.int(4)
        if extra>15: raise ValueError('額外牌組張數不支援')
        cur.pop(extra*4)
    if flag&32:
        rules=cur.int(4)
        if rules: raise ValueError('不是標準一對一回放')
    responses=0
    while cur.i<len(body):
        n=cur.int(1)
        if not n: raise ValueError('回放操作記錄失效')
        cur.pop(n)
        responses+=1
    if responses<1: raise ValueError('回放沒有可播放的操作')

def import_match(item, source, output, fetch=get):
    link=urljoin(source['url'],item['replay_url'])
    allowed={host(source['url']),*source.get('approved_replay_hosts',[])}
    suffix=Path(urlsplit(link).path).suffix.lower()
    if host(link) not in allowed or suffix not in ('.yrp','.yrpx'):
        raise ValueError('不是設定來源提供的原始回放')
    classic=suffix=='.yrp'
    if classic and item.get('completed') is not True:
        raise ValueError('主辦方未確認這份 .yrp 已打完')
    name=filename(item, '.yrp' if classic else '.yrpX')
    digest=item['sha256'].lower()
    if not re.fullmatch(r'[0-9a-f]{64}',digest): raise ValueError('缺少有效的原檔 SHA-256')
    blob=fetch(link,LIMIT)
    if sha256(blob).hexdigest()!=digest: raise ValueError('原始回放與主辦方提供的雜湊不符')
    if classic: verify_classic(blob)
    else: verify_replay(blob)
    dst=output/name
    if dst.exists() and sha256(dst.read_bytes()).hexdigest()!=digest:
        dst=dst.with_name(dst.stem+' - '+digest[:8]+dst.suffix)
    if dst.exists() and sha256(dst.read_bytes()).hexdigest()!=digest:
        raise ValueError('回放檔名衝突')
    if not dst.exists():
        atomic(dst,blob)
    provenance=dict(item,replay_url=link,source=source['url'],file=dst.name)
    atomic(dst.with_suffix('.json'),json.dumps(provenance,ensure_ascii=False,indent=2).encode())
    return digest,dst.name

def sync(root,store,fetch=get,now=None,refresh=True):
    now=now or datetime.now(TZ)
    cache=store/'tournament-index.json'
    state=load(cache,{})
    tournament_selected.add_sources(state)
    out=[]
    if refresh:
        try:
            found=events(fetch(OFFICIAL,2*1024*1024).decode('utf-8'))
        except (OSError,ValueError) as err:
            out.append('官方賽程暫未更新，保留上次結果：'+str(err)[:90])
        else:
            state['events']=found
            state['updated']=now.isoformat(timespec='seconds')
    rows=list(state.get('events',{}).values())
    today=now.astimezone(TZ).date().isoformat()
    rows=sorted(rows,key=lambda r:(r['day']>today,r['day']),reverse=True)
    sources=load(store/'tournament-sources.json',[])
    imported=state.setdefault('imported',{})
    new=0
    if refresh:
        for src in sources[:5]:
            try:
                if src.get('enabled') is not True: continue
                manifest=json.loads(fetch(src['url'],256*1024))
                if manifest.get('schema')!='duelstudio-tournament-v1': raise ValueError('不支援此賽事資料格式')
                for item in manifest['matches'][:24]:
                    try:
                        digest=item['sha256'].lower()
                        path=root/'replay'/'Tournament'/imported.get(digest,'')
                        if digest in imported and path.is_file(): continue
                        k,name=import_match(item,src,root/'replay'/'Tournament',fetch)
                        imported[k]=name
                        new+=1
                    except (OSError,ValueError,KeyError,TypeError,AttributeError,struct.error) as err:
                        if len(out)<3: out.append('未匯入一場對局：'+str(err)[:90])
            except (OSError,ValueError,KeyError,TypeError,AttributeError) as err:
                if len(out)<3: out.append('主辦方來源未更新：'+str(err)[:90])
        try:
            state['deck_index']=tournament_browser.collect(fetch,state.get('deck_index',{}))
            state['deck_updated']=now.isoformat(timespec='seconds')
        except (OSError,ValueError,KeyError,TypeError,IndexError,AttributeError) as err:
            out.append('公開構築同步失敗，保留上次資料')
        state['official_pairs']=tournament_official.sync_official(root,fetch,state.get('official_pairs',{}))
        tournament_selected.refresh_eligibility(state,fetch)
        atomic(cache,json.dumps(state,ensure_ascii=False,indent=2).encode())
    return tournament_browser.report(state,root,out)

if __name__=='__main__':
    import sys
    root=Path(__file__).resolve().parents[1]
    store=(Path(__file__).resolve().parents[2]/'使用者資料')
    action=sys.argv[2] if len(sys.argv)>=3 else ''
    try:
        if action in ('deck','replay') and len(sys.argv)==4:
            key=sys.argv[3]
            cache=store/'tournament-index.json'
            state=load(cache,{})
            tournament_selected.add_sources(state)
            if action=='deck':
                status=tournament_selected.focused_decks(root,state,key,get)
            else:
                status=tournament_selected.focused_video(root,state,key)
            atomic(cache,json.dumps(state,ensure_ascii=False,indent=2).encode())
            lines=tournament_browser.report(state,root,[status] if status and action=='deck' else [])
        else:
            lines=sync(root,store,refresh=(action!='cached'))
    except (OSError,ValueError,KeyError,TypeError,AttributeError,struct.error) as err:
        lines=['同步未完成：'+str(err)[:160]]
    if action not in ('cached','deck'):
        import subprocess
        worker=root/'studio'/'tournament_video_trial.py'
        if worker.is_file():
            try:
                subprocess.Popen([sys.executable,'-B',str(worker)],cwd=root,
                    stdin=subprocess.DEVNULL,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,
                    creationflags=(getattr(subprocess,'CREATE_NO_WINDOW',0)|getattr(subprocess,'BELOW_NORMAL_PRIORITY_CLASS',0)))
            except OSError:
                pass
    Path(sys.argv[1]).write_text('\n'.join(lines),encoding='utf-8')
