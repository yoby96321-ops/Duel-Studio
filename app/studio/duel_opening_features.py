
"""Observed opening and turn-one evidence for duel outcome research."""
from pathlib import Path
from collections import Counter
import json,struct,sys
from study import MAX,Cursor,content,read_replay,replay_packets

FACEUP=0x5
FIELD={4:7,8:8}
OLD_REPLAY_MODE=231

def roster(c,flag):
    names=[]
    for _ in range(2):
        n=1 if flag&8 else c.int(4) if flag&32 else 2 if flag&2 else 1
        if n!=1:raise ValueError('目前僅支援一對一')
        names.append(c.pop(40).decode('utf-16-le',errors='replace').split('\0')[0])
    return names

def decklists(blob):
    if len(blob)>MAX or blob[:4]!=b'yrp1':return None
    flag,stamp,d=content(b'yrpX'+blob[4:])
    if flag&(2|8|64):return None
    cur=Cursor(d)
    players=roster(cur,flag)
    lp=cur.int(4); hand=cur.int(4); draw=cur.int(4)
    if (lp,hand,draw)!=(8000,5,1):return None
    cur.pop(8 if flag&256 else 4)
    decks=[]
    for _ in range(2):
        n=cur.int(4)
        if not 40<=n<=60:return None
        main=[cur.int(4) for _ in range(n)]
        n=cur.int(4)
        if n>15:return None
        extra=[cur.int(4) for _ in range(n)]
        if not all(main+extra):return None
        decks.append({'main':sorted(main),'extra':sorted(extra)})
    if flag&32 and cur.int(4):return None
    return {'players':players,'stamp':stamp,'decks':decks}

def location(p,i,modern):
    if modern:return struct.unpack_from('<BBII',p,i)
    return struct.unpack_from('<BBBB',p,i)
def zone_key(loc):
    owner,zone,slot,_=loc
    return (owner,zone,slot) if owner in (0,1) and zone in FIELD and slot<FIELD[zone] else None
def position(loc,code):
    return {'face_up':bool(loc[3]&FACEUP),'code':code if loc[3]&FACEUP and code else None}
def long(data):
    return int.from_bytes(data,'little')

def extract(path):
    path=Path(path)
    rec=read_replay(path)
    with path.open('rb') as f:blob=f.read(MAX+1)
    flag,stamp,data=content(blob)
    modern=bool(flag&16); width=10 if modern else 4
    cur=Cursor(data); players=roster(cur,flag)
    cur.pop(8 if flag&256 else 4)
    board={}; reliable=False; issues=[]; lp=None; turns=0; first=None
    summons=Counter(); active=Counter(); negated=Counter(); seen_opponents=Counter()
    chains={}; stopped=set(); staged=None; deck=None
    def aggregate():
        side=[]
        for who in range(2):
            items=[{'zone':k[1],'slot':k[2],**v} for k,v in sorted(board.items()) if k[0]==who]
            side.append({'monsters':sum(r['zone']==4 for r in items),'backrow':sum(r['zone']==8 for r in items),
                         'public_cards':[r for r in items if r['code']],'unidentified':sum(not r['code'] for r in items),
                         'effects_started':active[who],'effects_negated':negated[who],
                         'negated_with_other_player_in_chain':seen_opponents[who]})
        return {'board_reliable':reliable,'issues':sorted(set(issues)),'lp':lp.copy() if lp else None,'sides':side,
                'summons':{'normal':summons[61],'special_events':summons[63],'flip':summons[65]},
                'attribution':'連鎖紀錄證明效果無效；不由此推定由哪張卡造成。'}
    for op,p in replay_packets(cur):
        if op==OLD_REPLAY_MODE and deck is None:
            try:deck=decklists(p)
            except (ValueError,struct.error):pass
        if turns>=2:continue
        if op==4 and len(p)>=(9 if modern else 10):
            lp=list(struct.unpack_from('<II',p,1 if modern else 2)); board={};reliable=True
        elif op==162:
            try:
                q=Cursor(p);q.pop(4 if modern else 1); temp={};health=[]
                for side in range(2):
                    health.append(q.int(4))
                    for field,limit in FIELD.items():
                        for slot in range(limit):
                            if q.int(1):
                                pos=q.int(1)
                                if modern or field==4:q.pop(4 if modern else 1)
                                k=(side,field,slot)
                                temp[k]=position((*k,pos),0)
                    q.pop(24 if modern else 6)
                board=temp;lp=health;reliable=True
            except ValueError:
                reliable=False; issues.append('盤面初始化不完整')
        elif op==40 and p and p[0] in (0,1):
            turns+=1
            if turns==1:first=p[0]
            if turns==2:staged=aggregate()
        elif op==50 and len(p)>=8+2*width and reliable:
            code=long(p[:4]); prev=location(p,4,modern); nxt=location(p,4+width,modern)
            old=zone_key(prev); new=zone_key(nxt)
            known=board.pop(old,None) if old is not None else None
            if old is not None and known is None:
                reliable=False;issues.append('有離場卡片的來源格未記錄')
            if new is not None:
                if new in board:
                    reliable=False;issues.append('有入場卡片覆及未清除的格')
                board[new]=position(nxt,code or (known or {}).get('code'))
        elif op==53 and len(p)==9 and reliable:
            loc=(p[4],p[5],p[6],p[8]); key=zone_key(loc)
            if key is not None and key in board:board[key]=position(loc,long(p[:4]))
        elif op in (36,55) and reliable:
            reliable=False;issues.append('首回合有洗牌覆蓋格或交換格，尚需核對')
        elif op in (91,92,94,100) and lp is not None and len(p)>=5 and p[0] in (0,1):
            who,n=p[0],long(p[1:5]);lp[who]=n if op==94 else max(0,lp[who]+(n if op==92 else -n))
        if turns!=1:continue
        if op in (61,63,65):summons[op]+=1
        elif op==70 and len(p)>4+width:
            loc=location(p,4,modern); target=zone_key(loc); who=p[4+width]
            if target is not None and board.get(target,{}).get('face_up') and long(p[:4]):
                board[target]=position(loc,long(p[:4]))
            ct=long(p[-(4 if modern else 1):])
            if 1<=ct<=255 and who in (0,1):
                chains[ct]=who;active[who]+=1
        elif op in (75,76) and len(p)==1 and p[0] in chains and p[0] not in stopped:
            ct=p[0];who=chains[ct];stopped.add(ct);negated[who]+=1
            if any(i>ct and side!=who for i,side in chains.items()):seen_opponents[who]+=1
        elif op==74:
            chains.clear();stopped.clear()
    if deck and deck['players']!=players:deck=None
    return {'schema':1,'replay_hash':rec.key,'recorded_at':stamp,'names':players,'first_player':first,
            'opening_decklists':deck['decks'] if deck else None,'format_and_banlist':None,
            'first_turn':staged,'has_reliable_result':rec.eligible,
            'y_first_player_won':rec.sample[-1] if rec.eligible else None,
            'excluded_reason':rec.reason,'win_probability':None}

if __name__=='__main__':
    print(json.dumps(extract(sys.argv[1]),ensure_ascii=False,indent=2))
