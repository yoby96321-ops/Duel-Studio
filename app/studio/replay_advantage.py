"""Public-state replay evaluation, independent of the EDOPro rule engine."""
from dataclasses import dataclass
from pathlib import Path
import struct

from study import Cursor, MAX, STEPS, content, replay_packets

# Packet layout: edo9300/edopro gframe/replay.cpp, core_utils.cpp and duelclient.cpp.
TRACKED = {4: '開始', 162: '盤面初始化'}

@dataclass(frozen=True)
class Point:
    lp: tuple
    monsters: tuple
    back: tuple
    turn: int
    seat: int
    phase: int
    board_ok: bool
    result: int | None = None

def frames(path):
    """Line up with the app timeline. No card identity or future packet is a feature."""
    with Path(path).open('rb') as f:
        blob=f.read(MAX+1)
    if len(blob)>MAX: raise ValueError('回放超過大小限制。')
    flags, _, data=content(blob)
    modern=bool(flags&16)
    c=Cursor(data)
    for _ in range(2):
        n=1 if flags&8 else (c.int(4) if flags&32 else (2 if flags&2 else 1))
        if not 1<=n<=16: raise ValueError('玩家數異常。')
        c.pop(40*n)
    c.pop(8 if flags&0x100 else 4)
    lp=None; board=[[0,0],[0,0]]; board_ok=False; seat=-1; turn=0; phase=0; result=None
    points=[]; start=None; winner_conflict=False
    for op, p in replay_packets(c):
        if op==4:
            off=1 if modern else 2
            if len(p)>=off+8:
                lp=list(struct.unpack_from('<II',p,off)); board=[[0,0],[0,0]]; board_ok=True
                start=tuple(lp)
        elif op==162:
            try:
                q=Cursor(p);q.pop(4 if modern else 1)
                new_lp=[]; new_board=[]
                for _ in range(2):
                    new_lp.append(q.int(4)); counts=[]
                    for zone,n in enumerate((7,8)):
                        count=0
                        for __ in range(n):
                            if q.int(1):
                                count+=1
                                q.pop(1)
                                if modern: q.pop(4)
                                elif zone==0: q.pop(1)
                        counts.append(count)
                    new_board.append(counts)
                    q.pop(24 if modern else 6)
                lp,board,board_ok=new_lp,new_board,True
            except ValueError:
                lp,board_ok=None,False
        elif op==40 and p and p[0] in (0,1):
            turn+=1; seat=p[0]; phase=0
        elif op==41 and len(p)>=2:
            phase=int.from_bytes(p[:2],'little')
        elif op==50 and board_ok:
            # Previous and destination: public controller/location only; never read card code.
            width=10 if modern else 4
            if len(p)<4+2*width+4:
                board_ok=False
            else:
                for offset,delta in ((4,-1),(4+width,1)):
                    player,zone=p[offset:offset+2]
                    if player in (0,1) and zone in (4,8):
                        board[player][0 if zone==4 else 1]+=delta
                board_ok=all(0<=v <= bound for b in board for v,bound in zip(b,(7,8)))
        elif op in (91,92,94,100) and lp is not None and len(p)>=5 and p[0] in (0,1):
            who,n=p[0],int.from_bytes(p[1:5],'little')
            lp[who]=n if op==94 else max(0,lp[who]+(n if op==92 else -n))
        elif op==5 and len(p)==2:
            result_next=p[0] if p[0] in (0,1) else 2
            winner_conflict=winner_conflict or result is not None
            result=2 if winner_conflict else result_next
        if op in STEPS and op!=50:
            points.append(Point(tuple(lp),tuple(x[0] for x in board),tuple(x[1] for x in board),turn,seat,phase,board_ok,result) if lp is not None else None)
            if len(points)>=10000: break
    return points, start, result, bool(flags & (2|8|64))
