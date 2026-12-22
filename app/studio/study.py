"""Read-only YRPX research and small, reproducible logistic baseline."""
from pathlib import Path
from dataclasses import dataclass
from collections import Counter
import csv
import hashlib
import lzma
import math
import struct

MAX = 16 * 1024 * 1024
STEPS = {4:'開始',5:'勝負',40:'新回合',41:'階段',50:'卡片移動',60:'通常召喚（宣告）',61:'通常召喚完成',62:'特殊召喚（宣告）',63:'特殊召喚完成',64:'反轉召喚（宣告）',65:'反轉召喚完成',70:'發動效果',71:'加入連鎖',72:'處理連鎖',73:'連鎖處理完成',74:'連鎖結束',90:'抽牌',91:'受到傷害',92:'回復 LP',94:'更新 LP',100:'支付 LP',110:'攻擊'}
PHASES = {1:'抽牌階段',2:'準備階段',4:'主要階段 1',8:'戰鬥開始',16:'戰鬥步驟',32:'傷害步驟',64:'傷害計算',128:'戰鬥階段',256:'主要階段 2',512:'結束階段'}
FEATURES = ('turn1_normal','turn1_special','turn1_activate','turn1_lp_lead')
FIELDS = ['match_id','recorded_utc','turns','turn1_normal','turn1_special','turn1_activate','turn1_lp_lead','first_player_won']

@dataclass
class Record:
    path: Path
    key: str
    stamp: int
    names: list
    events: list
    turns: int
    eligible: bool
    reason: str
    sample: tuple | None

class Cursor:
    def __init__(self, data):
        self.data, self.i = data, 0
    def pop(self, n):
        if n < 0 or self.i + n > len(self.data):
            raise ValueError('回放內容截斷或封包長度錯誤')
        old = self.i
        self.i += n
        return self.data[old:self.i]
    def int(self, n):
        return int.from_bytes(self.pop(n), 'little')

def content(blob):
    if len(blob) < 32 or blob[:4] != b'yrpX':
        raise ValueError('只接受 EDOPro 的串流 .yrpX 回放')
    flag, stamp, size = struct.unpack_from('<3I', blob, 8)
    head = 72 if flag & 0x200 else 32
    if len(blob) < head or (head == 72 and struct.unpack_from('<Q',blob,32)[0] != 1):
        raise ValueError('不支援的回放標頭')
    data = blob[head:]
    if flag & 1:
        if not 0 < size <= MAX:
            raise ValueError('回放解壓大小超出限制')
        prop = blob[24]
        dictionary = int.from_bytes(blob[25:29], 'little')
        lc, mix = prop % 9, prop // 9
        lp, pb = mix % 5, mix // 5
        if pb > 4 or lc + lp > 4 or not 4096 <= dictionary <= 32 * 1024 * 1024:
            raise ValueError('Invalid LZMA properties')
        try:
            d = lzma.LZMADecompressor(format=lzma.FORMAT_RAW, filters=[{
                'id': lzma.FILTER_LZMA1, 'dict_size': dictionary,
                'lc': lc, 'lp': lp, 'pb': pb,
            }])
            # EDOPro's LZMA SDK stops at the declared output size. Native
            # streams may omit an end marker and yield padding if over-read.
            data = d.decompress(data, max_length=size)
        except lzma.LZMAError as e:
            raise ValueError('回放無法解壓') from e
        if len(data) != size:
            raise ValueError('回放解壓大小與標頭不符')
    if not data or len(data) > MAX:
        raise ValueError('回放大小不符')
    return flag, stamp, data

def replay_packets(cursor):
    """Read framed messages; repeated copies of the same win are one event."""
    won_packets = set()
    while cursor.i < len(cursor.data):
        op, length = cursor.int(1), cursor.int(4)
        payload = cursor.pop(length)
        if op == 5 and len(payload) == 2:
            if payload in won_packets:
                continue
            won_packets.add(payload)
        yield op, payload

def read_replay(path):
    path = Path(path)
    with path.open('rb') as f:
        blob = f.read(MAX+1)
    if len(blob) > MAX:
        raise ValueError('回放超出 16 MB 限制')
    flag, stamp, data = content(blob)
    c = Cursor(data)
    teams = []
    for _ in range(2):
        n = 1 if flag & 8 else (c.int(4) if flag & 32 else (2 if flag & 2 else 1))
        if not 1 <= n <= 16:
            raise ValueError('玩家數異常')
        teams.append([c.pop(40).decode('utf-16-le',errors='replace').split('\0')[0] for _ in range(n)])
    c.pop(8 if flag & 0x100 else 4)
    names = [' / '.join(x) or f'玩家 {i+1}' for i,x in enumerate(teams)]
    sample_ok = not flag & (8|64) and all(len(x)==1 for x in teams)
    turns, first, winner, baseline, feature = 0, None, None, None, None
    lp, counts, events, win_count = None, Counter(), [], 0
    event_hash = hashlib.sha256()
    def label(side):
        return names[side] if side in (0,1) else '未定'
    for op, p in replay_packets(c):
        length = len(p)
        if op in (4,5,40,41,50,60,61,62,63,64,65,70,71,72,73,74,90,91,92,94,100,110):
            event_hash.update(struct.pack('<BI',op,length))
            event_hash.update(p)
        msg = ''
        if op == 4:
            off = 1 if flag & 16 else 2
            if len(p) < off+8:
                raise ValueError('開始封包不完整')
            lp = list(struct.unpack_from('<II',p,off))
            baseline = lp.copy()
            msg = f'{lp[0]} / {lp[1]} LP'
        elif op == 40:
            if not p or p[0] not in (0,1):
                raise ValueError('回合資料錯誤')
            turns += 1
            msg = label(p[0])
            if turns == 1:
                first = p[0]
            if turns == 2 and lp is not None and first in (0,1):
                feature = (counts[61],counts[63],counts[70],lp[first]-lp[1-first])
        elif op == 41 and len(p) >= 2:
            msg = PHASES.get(int.from_bytes(p[:2],'little'), p[:2].hex())
        elif op == 5:
            if len(p)!=2:
                raise ValueError('勝負封包不完整')
            winner = p[0]
            win_count += 1
            msg = f'{label(winner)}獲勝' if winner in (0,1) else '平手或未判定'
        elif op in (91,92,94,100) and len(p)>=5 and p[0] in (0,1):
            side, amount = p[0], int.from_bytes(p[1:5],'little')
            if lp is not None:
                lp[side] = amount if op==94 else max(0,lp[side]+(amount if op==92 else -amount))
            msg = f'{label(side)}：{amount}'
        elif op in (60,62,64,70) and len(p)>=4:
            msg = f'卡號 {int.from_bytes(p[:4],"little"):08}'
        if turns == 1 and op in (61,63,70):
            counts[op] += 1
        if op in STEPS and op != 50 and len(events) < 10000:
            events.append((turns,STEPS[op],msg))
    ok = sample_ok and feature is not None and baseline == [8000,8000] and win_count == 1 and winner in (0,1) and stamp > 0
    why = ('\u52dd\u8ca0\u8cc7\u6599\u4e92\u76f8\u77db\u76fe\uff0c\u4e0d\u7d0d\u5165\u8a13\u7df4\u3002' if win_count > 1 else
           '單人關卡／起手測試，只供回放。' if flag & (8 | 64) else
           '僅收錄 1 對 1、雙方 8000 LP、已進入第 2 回合且有勝負的對局。') if not ok else ''
    return Record(path,event_hash.hexdigest(),stamp,names,events,turns,ok,why,(*feature,int(winner==first)) if ok else None)

def clean(records):
    clean_data, seen = [], set()
    for r in sorted(records,key=lambda r:(r.stamp,r.key)):
        if r.eligible and r.key not in seen:
            seen.add(r.key)
            clean_data.append(r)
    return clean_data

def export_csv(path, rows):
    from datetime import datetime, timezone
    with open(path,'w',encoding='utf-8-sig',newline='') as f:
        w=csv.writer(f)
        w.writerow(FIELDS)
        for r in rows:
            w.writerow([r.key,datetime.fromtimestamp(r.stamp,timezone.utc).isoformat(),r.turns,*r.sample])

def fit(rows):
    """Time split at a timestamp boundary, scale on training only; no fake rows."""
    if len(rows) < 30:
        raise ValueError(f'目前 {len(rows)} 場可用；至少需要 30 場有勝負的合格對局。')
    pivot = rows[int(len(rows)*.8)].stamp
    cut = sum(r.stamp < pivot for r in rows)
    if cut<20 or len(rows)-cut<6:
        raise ValueError('不同時間的對局不足，無法切出至少 20 場訓練與 6 場測試。')
    train = [r.sample for r in rows[:cut]]
    test = [r.sample for r in rows[cut:]]
    if len({r[-1] for r in train}) != 2:
        raise ValueError('訓練集需要有先攻勝和先攻敗兩種結果。')
    avg = [sum(r[j] for r in train)/len(train) for j in range(4)]
    sd = [math.sqrt(sum((r[j]-avg[j])**2 for r in train)/len(train)) or 1 for j in range(4)]
    def scale(x):
        return [1]+[(x[j]-avg[j])/sd[j] for j in range(4)]
    w=[0.0]*5
    def predict(x):
        z = max(-40,min(40,sum(a*b for a,b in zip(w,scale(x)))))
        return 1/(1+math.exp(-z))
    xs = [scale(x) for x in train]
    for _ in range(450):
        g=[0.0]*5
        for x,row in zip(xs,train):
            z=max(-40,min(40,sum(a*b for a,b in zip(w,x))))
            e = 1/(1+math.exp(-z))-row[-1]
            for j in range(5):
                g[j] += e*x[j]
        for j in range(5):
            w[j] -= .1*(g[j]/len(train)+(0.02*w[j] if j else 0))
    base=sum(r[-1] for r in train)/len(train)
    pairs=[(predict(r),r[-1]) for r in test]
    brier=sum((p-y)**2 for p,y in pairs)/len(test)
    brier_base=sum((base-y)**2 for _,y in pairs)/len(test)
    return predict, len(train), len(test), brier, brier_base
