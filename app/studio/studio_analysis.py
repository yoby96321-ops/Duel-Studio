'''Headless, local analysis bridge; uses the original Duel Studio replay pipeline.'''
from pathlib import Path
import sys
from study import read_replay

def opening_notes(path):
    import sqlite3
    from duel_opening_features import extract
    item=extract(path)
    state=item['first_turn']
    if not state or not state['board_reliable']:
        return ''
    ids=list({v['code'] for s in state['sides'] for v in s['public_cards'] if v['code']})
    names={}
    root=Path(__file__).resolve().parents[1]
    for file in (root/'config/languages/Chinese-Traditional-TW/cards-zh-tw-standard-supplement.cdb',
                 root/'config/languages/Chinese-Traditional-TW/cards-zh-tw.cdb',root/'expansions/cards.cdb'):
        if not ids or not file.is_file():continue
        try:
            with sqlite3.connect(file.resolve().as_uri()+'?mode=ro',uri=True) as c:
                for id,name in c.execute('SELECT id,name FROM texts WHERE id IN ('+','.join('?' for _ in ids)+')',ids):
                    if name:names.setdefault(id,name)
        except sqlite3.Error:continue
    chunks=[]
    for i,s in enumerate(state['sides']):
        monsters=[names.get(x['code'],str(x['code'])) for x in s['public_cards'] if x['zone']==4]
        who=str(item['names'][i] or ('玩家 '+str(i+1)))[:18]
        pieces=f"{who} {s['monsters']} 怪／{s['backrow']} 魔陷"
        if monsters:pieces+='（'+'、'.join(monsters[:5])+'）'
        if s['effects_negated']:pieces+=f"；{s['effects_negated']} 個效果被無效"
        chunks.append(pieces)
    s=state['summons']
    return '首回合：'+f"通召 {s['normal']}、特召完成事件 {s['special_events']}。"+'｜'.join(chunks)


def timeline(path):
    import struct
    from replay_advantage import frames
    r=read_replay(path)
    points,_,_,_=frames(path)
    try: first_summary=opening_notes(path)
    except (OSError,ValueError,struct.error):first_summary=''
    def safe(value):
        return ' '.join(str(value).split())[:280]
    yield 'TIMELINE\t'+safe(path.stem)+' ｜ 逐手事件與盤面紀錄'
    for i,((turn,event,note),p) in enumerate(zip(r.events,points),1):
        short=f'{i:03}  回合 {turn}  {event}'
        value=-1
        if p is None:
            report='這一步沒有可用的公開資訊。'
        else:
            label=[safe(n)[:25] for n in r.names]
            stats=f'{label[0]}：{p.lp[0]:,} LP　｜　{label[1]}：{p.lp[1]:,} LP'
            if p.result is not None:
                report=f'最終結果：{label[p.result]} 勝出。' if p.result in (0,1) else '最終結果：平局或紀錄不一致。'
                if p.result in (0,1): value=1000 if p.result==0 else 0
            elif not p.board_ok:
                report='這一步的場面資訊不足。'
            else:
                report=f'怪獸 {p.monsters[0]} : {p.monsters[1]}　｜　魔陷 {p.back[0]} : {p.back[1]}'
            report+=f'　　{stats}'
        if turn==2 and event=='新回合' and first_summary:
            report+='　　'+first_summary
            first_summary=''
        if note: report+=f'　　事件：{safe(note)}'
        yield f'{value}\t{safe(short)}\t{safe(report)}'

def main():
    dest,action,*features=sys.argv[1:]
    try:
        if action=='timeline':
            lines=list(timeline(Path(features[0])))
        else:
            lines=['舊預測與模型已移除。']
    except (OSError,ValueError) as e:
        lines=[f'資料分析失敗：{e}']
    Path(dest).write_text('\n'.join(lines),encoding='utf-8')

if __name__=='__main__':
    main()
