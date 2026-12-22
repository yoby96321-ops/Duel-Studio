
"""Create twenty labeled practice presets; keep original deck files."""
from pathlib import Path
import json,re,sys
from collections import Counter
sys.path.insert(0,str(Path(__file__).resolve().parent))
from popular_decks import card_db,banlist,resolve,EXTRA
from tournament_analysis import atomic
ROOT=Path(__file__).resolve().parents[1]
REF=ROOT.parent/'原始碼與開發/LocaleAudit/WindBotRuntimeSource'
STAGE=ROOT.parent/'使用者資料/PopularDecks/NextRuntime'
REGISTRY=[
 ('StudioElfnote','耀聖'),('Albaz','烙印'),('BE2025','青眼白龍・新版'),('Labrynth','白銀城'),
 ('MalissOCG','碼麗絲'),('Ryzeal','雷盟'),('Exosister','驅魔修女'),('Yubel','尤貝爾'),
 ('Apophis','阿匹卜'),('Blackwing','黑羽'),('StudioCyberDragon','電子龍'),('Evilswarm','侵略魔人'),
 ('Gravekeeper','守墓'),('Graydle','灰籃'),('Lightsworn','光道'),('Nekroz','影靈衣'),
 ('Neko','貓牌'),('SacredBeast','三幻魔・新版'),('SuperheavySamurai','超重武者'),('Zefra','源質')]
POOL=[14558127,23434538,10045474,97268402,59438930,73642296,27204311,94145021,
 42141493,87126721,84192580,12580477,83764718,53129443,18144506,58921041,
 75878039,15693423,84749824,23002292,1475311,99247970,73628505,82732705,19665973,
 14531228,41420027,54447022,35261759,41999284]
ELF_MAIN={56651978:3,13597785:3,59581480:3,85976588:3,12375297:3,64491754:3,
          24092792:2,50590801:2,58809685:2,90880453:1}
ELF_EXTRA={5559570:2,42302563:2,84815190:1,50954680:1,96633955:1,5041348:1,
           60465049:1,50091196:1,82044279:1}
def read_ydk(p):
    z='main'; out={v:[] for v in ('main','extra','side')}
    for line in p.read_text(encoding='utf-8-sig').splitlines():
        line=line.strip()
        if line=='#extra':z='extra'
        elif line=='!side':z='side'
        elif line.isdigit():out[z].append(int(line))
    return out
def customize(inp,cards,names,ban,elf=False):
    kept={z:[] for z in ('main','extra','side')}
    counts=Counter(); removed=[]
    def add(z,c):
        if c not in cards:return False
        a,ot,t=cards[c]
        if not ot&1 or t&(0x4000|0x8000000) or (z=='main' and t&EXTRA) or (z=='extra' and not t&EXTRA):return False
        if counts[a]>=min(ban.get(a,3),ban.get(c,3)):return False
        kept[z].append(c);counts[a]+=1
        return True
    for z in kept:
        for c in inp[z]:
            if not add(z,c):removed.append({'zone':z,'id':c})
    added=[]
    for c in POOL*3:
        if len(kept['main'])>=40:break
        if add('main',c):added.append({'zone':'main','id':c})
    if elf and (not all(c in kept['extra'] for c in (5559570,42302563)) or sum(c in ELF_MAIN for c in kept['main'])<18):
        raise ValueError('Elfnote engine cards unavailable')
    resolve([(z,n,str(c),str(c)) for z,ids in kept.items() for c,n in Counter(ids).items()],cards,names,ban)
    return kept,removed,added
def run():
    cards,names=card_db();ban=banlist()
    if len(REGISTRY)!=20:raise ValueError('wrong count')
    upstream={}
    for f in (REF/'Game/AI/Decks').glob('*.cs'):
        v=f.read_text(encoding='utf-8-sig',errors='replace')
        m=re.search(r'\[Deck\("([^"]+)",\s*"([^"]+)"',v)
        if m:upstream[m[1]]=m[2]
    upstream['StudioElfnote']='AI_StudioElfnote'
    upstream['StudioCyberDragon']='AI_CyberDragon'
    package=[]
    for i,(engine,label) in enumerate(REGISTRY,1):
        base=upstream[engine]
        if engine=='StudioElfnote':
            inp={'main':[c for c,n in ELF_MAIN.items() for _ in range(n)],
                 'extra':[c for c,n in ELF_EXTRA.items() for _ in range(n)],'side':[]}
        else:inp=read_ydk(REF/'Decks'/(base+'.ydk'))
        if len(inp['main'])<20:raise ValueError('source deck is too small '+engine)
        zones,removed,added=customize(inp,cards,names,ban,engine=='StudioElfnote')
        display=f'{i:02} 專屬｜{label}'; filename=display.replace('｜','-')+'.ydk'
        raw=('#Duel Studio 2026.10 OCG practice preset; not a reported tournament list.\n'+'\n'.join(
             ['#main',*map(str,zones['main']),'#extra',*map(str,zones['extra']),'!side',*map(str,zones['side'])])+'\n').encode('utf-8')
        atomic(STAGE/'Decks'/(base+'.ydk'),raw); atomic(STAGE/'PlayerDecks'/filename,raw)
        package.append({'engine':engine,'asset':base+'.ydk','file':filename,'name':display,'archetype':label,
                        'main':len(zones['main']),'extra':len(zones['extra']),'side':len(zones['side']),
                        'removed':removed,'added':added})
    atomic(STAGE/'pack.json',json.dumps(package,ensure_ascii=False,indent=2).encode('utf-8'))
    for d in package: print(d['engine'],d['asset'],d['main'],d['extra'],d['side'],len(d['removed']),len(d['added']))
if __name__=='__main__':run()
