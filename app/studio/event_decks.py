"""Bind participant labels to the exact deck and seat stored in a native replay."""
from collections import Counter
import re
import study
import studio_events as ev
import studio_train as tr
import auto_series as series

SERIES = {
    'Goblin Memento':'格布林百羅剎＋冥銘途', 'Ryzeal':'雷熱渦爐',
    'Maliss':'碼麗絲', 'Yubel':'尤貝爾', 'Snake-Eye':'蛇眼', 'Angelechy':'具象天使',
    'Elfnote':'耀聖', 'Blitzclique':'雷盟', 'Fairy Tail':'妖精傳姬', 'Radiant Typhoon':'絢嵐',
    'Kewl Tune':'殺手旋律', 'Sky Striker':'閃刀姬', 'Vanquish Soul':'對擊鬥魂',
    'Branded':'烙印', 'Branded Dracotail':'烙印＋星宿', 'Dracotail':'星宿',
}
BUILDS = {
    '510601.ydk':'刻魔＋尤貝爾', '510604.ydk':'刻魔＋蛇眼',
    '617027.ydk':'K9＋對擊鬥魂', '718936.ydk':'絢嵐＋閃刀姬', '743637.ydk':'絢嵐＋閃刀姬',
    '743623.ydk':'魔女工藝＋恩底彌翁＋妖精傳姬',
}


def title(deck):
    return BUILDS.get(deck.get('file'), SERIES.get(deck['series'], deck['series']))


def replay_decks(blob):
    flags,_,data=study.content(blob)
    stream=study.Cursor(data)
    def players(cur,bits):
        names=[]
        for _ in range(2):
            if bits & 32 and cur.int(4)!=1:
                raise ValueError('此回放不是一對一賽事')
            names.append(cur.pop(40).decode('utf-16le',errors='replace').split('\0')[0])
        return names
    names=players(stream,flags)
    stream.pop(8 if flags & 256 else 4)
    old=next((p for op,p in study.replay_packets(stream) if op==231 and p.startswith(b'yrp1')),None)
    if not old:
        raise ValueError('回放缺少原始牌組')
    bits,_,body=study.content(b'yrpX'+old[4:])
    cur=study.Cursor(body)
    if players(cur,bits)!=names:
        raise ValueError('回放的座位資料不一致')
    cur.pop(12+(8 if bits & 256 else 4))
    def zone(limit):
        count=cur.int(4)
        if count>limit:
            raise ValueError('回放牌組張數超出限制')
        return sorted(cur.int(4) for _ in range(count))
    return [(name,zone(60),zone(15)) for name in names]


def bind(path, decks, houston=False):
    labels=[]
    used=set()
    for name,main,extra in replay_decks(path.read_bytes()):
        token=re.fullmatch(r'SIM (Pascal|Manuel|A|B) G([123])',name)
        if not token:
            raise ValueError('無法辨識回放選手')
        seat=('Pascal','Manuel') if houston else ('A','B')
        i=seat.index(token[1])
        if i in used:
            raise ValueError('出現重複座位')
        used.add(i)
        d=decks[i]
        if houston:
            expected=tr.check(ev.ydk(d))
            if token[2]=='2' and i==0:
                # The curated second game sides three Purulia in for three Fuwalos.
                for _ in range(3):
                    expected[0].remove(42141493)
                    expected[0].append(84192580)
        else:
            expected=tr.check((series.STORE/d['file']).read_text(encoding='utf-8-sig'))
        if sorted(expected[0])!=main or sorted(expected[1])!=extra:
            raise ValueError(f"{d['player']} 的回放卡號與牌表不一致，請重新產生推演。")
        short=token[1] if houston else token[1]+' '+d['player'].split()[0]
        if '參考' in d['player']:
            short=token[1]+' 參考'
        labels.append(dict(label=short+'｜'+title(d),main=main,extra=extra))
    tr.dump(path.with_name(path.name+'.labels.json'),labels)
    return labels


def prepare(event,row,signal):
    if 'houstonGame' in signal:
        k=signal['houstonGame']
        for n in ([k] if k else [1,2]):
            bind(series.OUTPUT/f'Houston-G{n}.yrpX',event['decks'],True)
    else:
        for digest in signal['games']:
            bind(series.OUTPUT/(digest+'.yrpX'),row['match']['pair'])


if __name__=='__main__':
    seen=set()
    for item in ev.library():
        v=series.key(item['video'])
        if v in seen:
            continue
        seen.add(v)
        if v==ev.VID:
            prepare(item,{},dict(houstonGame=0))
            continue
        row=series.status(v)
        if series.complete(row):
            for game in row['games']:
                result=bind(series.OUTPUT/(game['sha256']+'.yrpX'),row['match']['pair'])
                print(v,[x['label'] for x in result])
