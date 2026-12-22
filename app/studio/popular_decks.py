
"""Install only complete, verified public OCG decklists; do not edit existing decks."""
from collections import Counter,defaultdict
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import hashlib,json,os,re,sqlite3,time,unicodedata
from bs4 import BeautifulSoup
from tournament_analysis import atomic,get
from tournament_browser import BASE,metadata,construction,page,LOCAL_CODES
ROOT=Path(__file__).resolve().parents[1]
WORK=(Path(__file__).resolve().parents[2]/'使用者資料')/'PopularDecks'
EXTRA=0x40|0x2000|0x800000|0x4000000
BANNAME='2026.10 OCG'

def norm(s):return ''.join(x for x in unicodedata.normalize('NFKC',str(s)).casefold() if x.isalnum())
def links(url,pattern):
    soup=BeautifulSoup(get(url,2300000),'html.parser')
    return list(dict.fromkeys(int(m[1]) for a in soup.select('a[href]') if (m:=re.match(pattern,a['href']))))
def card_db():
    card={}; names=defaultdict(set)
    loc=ROOT/'config/languages/Chinese-Traditional-TW'
    for f in [ROOT/'expansions/cards.cdb',ROOT/'repositories/delta-bagooska/cards.delta.cdb']:
        if not f.is_file():continue
        with sqlite3.connect(f.as_uri()+'?mode=ro',uri=True) as db:
            for i,alias,ot,typ,name in db.execute('select d.id,d.alias,d.ot,d.type,t.name from datas d left join texts t on d.id=t.id'):
                card[i]=(alias or i,ot,typ)
                if name:names[norm(name)].add(i)
    for f in (loc/'cards-zh-tw.cdb',loc/'cards-zh-tw-standard-supplement.cdb'):
        if not f.is_file():continue
        with sqlite3.connect(f.as_uri()+'?mode=ro',uri=True) as db:
            for i,name in db.execute('select id,name from texts'):
                if i in card and name:names[norm(name)].add(i)
    return card,names
def banlist():
    b={}; active=False; found=False
    p=ROOT/'repositories/lflists/OCG.lflist.conf'
    for line in p.read_text(encoding='utf-8-sig').splitlines():
        if line.startswith('!'):
            active=line[1:].strip()==BANNAME
            found|=active
        elif active:
            m=re.match(r'^(\d+)\s+([0-3])\b',line)
            if m:b[int(m[1])]=int(m[2])
    if not found or not b:raise ValueError('missing current named OCG banlist')
    return b
def resolve(items,card,names,ban):
    zones={z:[] for z in ('main','extra','side')}
    aliases=Counter()
    for zone,n,name,s in items:
        s=LOCAL_CODES.get(s,s)
        c=int(s) if str(s).isdigit() else 0
        if c not in card:
            ids=names.get(norm(name),set())
            if len(ids)==1:c=next(iter(ids))
        if c not in card:raise ValueError('卡號缺少')
        alias,ot,typ=card[c]
        if not (ot&1) or typ&(0x4000|0x8000000):raise ValueError('非目前本機 OCG 卡池')
        if (zone=='main' and typ&EXTRA) or (zone=='extra' and not typ&EXTRA):raise ValueError('區域不合')
        aliases[alias]+=n
        if aliases[alias]>min(ban.get(alias,3),ban.get(c,3)):raise ValueError('超過本機禁限')
        zones[zone].extend([c]*n)
    if not (40<=len(zones['main'])<=60 and len(zones['extra'])<=15 and len(zones['side'])<=15):raise ValueError('整副張數不符')
    return zones
def label(v):return re.sub(r'[\\/:*?"<>|\x00-\x1f]+','_',v)[:43].strip(' .')
def save(p,data):atomic(p,json.dumps(data,ensure_ascii=False,indent=2).encode('utf-8'))
def run():
    WORK.mkdir(parents=True,exist_ok=True)
    status=WORK/'progress.json'
    card,names=card_db();ban=banlist()
    series=links(BASE+'/decks',r'^/decks/series/(\d+)(?:$|\?)')[:25]
    def series_items(i):
        try:return links(BASE+f'/decks/series/{i}',r'^/decks/(\d+)(?:$|\?)')[:7]
        except (OSError,ValueError):return []
    with ThreadPoolExecutor(max_workers=5) as pool:
        ids=list(dict.fromkeys(d for values in pool.map(series_items,series) for d in values))
    save(status,{'phase':'checking','candidates':len(ids),'processed':0})
    out=[]; problems=Counter(); seen=set(); loaded=[]
    preload=(Path(__file__).resolve().parents[2]/'使用者資料')/'tournament-index.json'
    try:
        cache=json.loads(preload.read_text(encoding='utf-8')).get('deck_index',{})
    except (OSError,ValueError):cache={}
    def one(i):
        try:
            old=cache.get(str(i),{})
            if old.get('env')=='2026.10' and old.get('cards'):
                r=old;items=r['cards']
            else:
                body=get(BASE+f'/decks/{i}',2100000)
                r=metadata(page(body,f'deck-{i}'))
                if r['env']!='2026.10':return ('其他禁限版本',None)
                items=construction(body,r)
            zones=resolve(items,card,names,ban)
            digest=hashlib.sha256(json.dumps({k:sorted(v) for k,v in zones.items()},sort_keys=True).encode()).hexdigest()
            return ('ok',{'id':i,'series':r['series'],'event':r['title'],'day':r['day'],'rank':r['rank'],
                          'source':BASE+f'/decks/{i}','zones':zones,'fingerprint':digest,'banlist':BANNAME})
        except (ValueError,OSError,KeyError,IndexError,TypeError) as ex:
            msg=str(ex)
            return (msg if msg in ('卡號缺少','非目前本機 OCG 卡池','超過本機禁限','區域不合','整副張數不符') else '原始牌表缺資料或讀取失敗',None)
    with ThreadPoolExecutor(max_workers=5) as pool:
        for count,(reason,row) in enumerate(pool.map(one,ids),1):
            if row is None:problems[reason]+=1
            elif row['fingerprint'] in seen:problems['重複牌組']+=1
            else:
                seen.add(row['fingerprint'])
                name=f"熱門OCG-{label(row['series'])}-{row['id']}.ydk"
                f=ROOT/'deck'/name
                lines=['#iCard '+row['source'],'#main',*(str(x) for x in row['zones']['main']),
                       '#extra',*(str(x) for x in row['zones']['extra']),'!side',*(str(x) for x in row['zones']['side'])]
                body=('\n'.join(lines)+'\n').encode('utf-8')
                if f.exists() and f.read_bytes()!=body:
                    problems['已有同名自訂牌組，不覆蓋']+=1
                else:
                    if not f.exists():atomic(f,body)
                    row['file']=name;out.append(row)
            if count%15==0:save(status,{'phase':'checking','candidates':len(ids),'processed':count,'installed':len(out),'excluded':dict(problems)})
    allrows={'schema':1,'banlist':BANNAME,'checked':time.time(),'candidates':len(ids),'decklists':out,'excluded':dict(problems)}
    save(WORK/'library.json',allrows)
    save(status,{'phase':'complete','candidates':len(ids),'installed':len(out),
                 'series':dict(Counter(row['series'] for row in out)),'excluded':dict(problems)})
    return {'installed':len(out),'series':dict(Counter(row['series'] for row in out)),'excluded':dict(problems)}

if __name__=='__main__': print(json.dumps(run(),ensure_ascii=False))
