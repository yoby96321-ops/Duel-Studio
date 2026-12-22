"""Discover public KONAMI events; import only verified native organizer replays."""
from datetime import datetime, timedelta, timezone
from html import unescape
from hashlib import sha256
import json, os, re, struct, tempfile
from pathlib import Path
from urllib.parse import urljoin, urlsplit
from urllib.request import Request, urlopen, build_opener, HTTPRedirectHandler
from study import Cursor, content, replay_packets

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

def filename(item):
    event,a,b=[text(item[k]) for k in ('event','deck_a','deck_b')]
    when=datetime.fromisoformat(item['start_at'])
    if not (event and a and b and when.utcoffset() is not None):
        raise ValueError('缺少賽事名稱、已確認的雙方牌組，或帶時區的比賽時間')
    def safe(s,cap): return MATCH_SAFE.sub('_',s).strip(' .')[:cap]
    return f"{safe(event,55)} - {when.astimezone(TZ):%Y%m%d-%H%M%S} - {safe(a,44)} vs {safe(b,44)}.yrpX"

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

def import_match(item, source, output, fetch=get):
    name=filename(item)
    link=urljoin(source['url'],item['replay_url'])
    allowed={host(source['url']),*source.get('approved_replay_hosts',[])}
    if host(link) not in allowed or not urlsplit(link).path.lower().endswith('.yrpx'):
        raise ValueError('不是設定來源提供的 .yrpX')
    digest=item['sha256'].lower()
    if not re.fullmatch(r'[0-9a-f]{64}',digest): raise ValueError('缺少有效的原檔 SHA-256')
    blob=fetch(link,LIMIT)
    if sha256(blob).hexdigest()!=digest: raise ValueError('原始回放與主辦方提供的雜湊不符')
    verify_replay(blob)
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
        atomic(cache,json.dumps(state,ensure_ascii=False,indent=2).encode())
    updated=state.get('updated','尚未取得')
    report=[f'官方賽事：{len(rows)} 筆　｜　最後更新：{updated[:16].replace("T"," ")}（台灣時間）',
            f'已匯入原始回放：{len(imported)} 場'+(f'（本次新增 {new} 場）' if refresh else ''),
            '僅有公告、比分或直播的場次，不會產生模擬器回放。',
            '匯入的對局請到「對局回放」→ Tournament。']
    if not any(s.get('enabled') is True for s in sources if isinstance(s,dict)):
        report.append('目前未設定有提供原始回放的主辦方。')
    return report+out+['',*['　'+r['day']+'  '+r['title'] for r in rows[:5]]]

if __name__=='__main__':
    import sys
    root=Path(__file__).resolve().parents[1]
    store=(Path(__file__).resolve().parents[2]/'使用者資料')
    try:
        lines=sync(root,store,refresh=(len(sys.argv)<3 or sys.argv[2]!='cached'))
    except (OSError,ValueError,KeyError,TypeError,AttributeError,struct.error) as err:
        lines=['同步未完成：'+str(err)[:160]]
    Path(sys.argv[1]).write_text('\n'.join(lines),encoding='utf-8')
