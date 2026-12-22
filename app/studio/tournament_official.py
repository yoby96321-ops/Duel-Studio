"""Prototype: collect participants and public deck lists from KONAMI coverage."""
from datetime import date
from collections import defaultdict
from difflib import SequenceMatcher
from pathlib import Path
import re, sqlite3, unicodedata
from urllib.parse import urlsplit
from bs4 import BeautifulSoup

BASE='https://yugiohblog.konami.com'
# Publisher event feed and public VOD identifier, not annotations or deck data.
PROVIDERS=[
    dict(index=BASE+'/2025/ycs/ycs-houston-event-table-of-contents/',
         title='2025 YCS Houston（TCG）',day='2025-04-06',
         video='zW8zR1ro00E',profile='ycs-houston-2025',
         final_coverage=BASE+'/2025/ycs/watch-the-conclusion-of-ycs-houston-live-on-youtube-and-twitch/',
         final_offset=33481),
]
ZONES=('main','extra','side')

def normalize(text):
    return ''.join(c for c in unicodedata.normalize('NFKC',text).casefold() if c.isalnum())

def article(body):
    soup=BeautifulSoup(body,'html.parser')
    post=soup.select_one('article.type-post')
    if not post: raise ValueError('KONAMI 文章格式無法讀取')
    return post

def find_links(body,index):
    year=urlsplit(index).path.split('/')[1]
    if not re.fullmatch(r'20[0-9]{2}',year): raise ValueError('未知賽事年份')
    out={}
    for a in article(body).select('a[href]'):
        label=' '.join(a.stripped_strings).casefold()
        kind=('decks' if re.search(r'\btop (?:4|8|16|32) deck lists\b',label) else
              'pair' if 'final pairing' in label and 'semi-final' not in label else None)
        if not kind: continue
        # The official CMS includes legacy same-site links using an IP.
        # Extract only the slug, reconstruct under the preapproved public publisher host.
        slug=urlsplit(a['href']).path.rstrip('/').rsplit('/',1)[-1]
        if not re.fullmatch(r'[a-z0-9-]{5,150}',slug): continue
        if kind=='decks' and any(w in slug for w in ('time-wizard','genesys','speed-duel','dragon-duel')): continue
        out.setdefault(kind,BASE+f'/{year}/ycs/{slug}/')
    if set(out)!={'pair','decks'}: raise ValueError('缺少官方配對或公開牌表')
    return out

def parse_decks(body):
    found={}
    cur=None
    zone=None
    for line in article(body).stripped_strings:
        line=' '.join(line.split())
        m=re.fullmatch(r"(\d+)(?:st|nd|rd|th) Place\s*[-–—:]\s*(.+)",line,re.I)
        if m:
            cur={'rank':int(m[1]),'player':m[2],'cards':[],'declared':{}}
            found.setdefault(normalize(cur['player']),cur)
            zone=None
            continue
        if cur is None: continue
        m=re.fullmatch(r'(Main|Extra|Side) Deck:\s*(\d+)(?:\s+cards?)?',line,re.I)
        if m:
            zone=m[1].lower()
            cur['declared'][zone]=int(m[2])
            continue
        m=re.fullmatch(r'([1-3])\s+(.+)',line)
        if m and zone: cur['cards'].append([zone,int(m[1]),m[2]])
    for k,r in list(found.items()):
        tally={z:sum(n for zone,n,_ in r['cards'] if zone==z) for z in ZONES}
        if (set(r['declared'])!=set(ZONES) or tally!=r['declared'] or
            not 40<=tally['main']<=60 or any(tally[z]>15 for z in ('extra','side'))):
            del found[k]
    return found

def official_names(body,pool):
    text=' '.join(article(body).stripped_strings)
    # Require an explicit head-to-head statement, not ranking adjacency.
    matches=re.findall(r'([A-Z][\w .’\'-]+?) and (?:his|her|their) (.+?) Deck will be facing off against ([A-Z][\w .’\'-]+?) and (?:his|her|their) (.+?) Deck',text)
    for a,deck_a,b,deck_b in matches:
        for n,pa in pool.items():
            if not normalize(a).endswith(n): continue
            nb=normalize(b)
            if nb in pool and nb!=n: return [(pa,deck_a),(pool[nb],deck_b)]
    raise ValueError('公開牌表未能核對到同場兩位選手')

def card_index(root):
    idx=defaultdict(set)
    for f in [root/'expansions'/'cards.cdb',root/'repositories'/'delta-bagooska'/'cards.delta.cdb']:
        if not f.is_file(): continue
        with sqlite3.connect(f.as_uri()+'?mode=ro',uri=True) as c:
            for i,name,alias in c.execute('select texts.id,texts.name,datas.alias from texts join datas on texts.id=datas.id where (datas.ot & 3) != 0'):
                idx[normalize(name)].add(alias or i)
    return {k:next(iter(x)) for k,x in idx.items() if k and len(x)==1}

def sync_official(root,fetch,prior):
    idx=card_index(root)
    out=dict(prior)
    for e in PROVIDERS:
        try:
            refs=find_links(fetch(e['index'],1400000),e['index'])
            deck_pool=parse_decks(fetch(refs['decks'],1400000))
            sides=official_names(fetch(refs['pair'],1400000),deck_pool)
            decks=[]
            for number,(record,series) in enumerate(sides,1):
                cards=[]
                for z,n,name in record['cards']:
                    code=idx.get(normalize(name),0)
                    cards.append([z,n,name,str(code).zfill(8) if code else '未對應卡號'])
                decks.append({'id':-number,'rank':number,'series':series,'env':'TCG',
                              'player':record['player'],'cards':cards})
            out[e['profile']]={**e,'references':refs,'decks':decks}
        except (KeyError,ValueError,OSError,sqlite3.Error) as err:
            print(f"Official coverage: {type(err).__name__}",file=__import__('sys').stderr)
    return out
