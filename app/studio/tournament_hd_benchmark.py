
"""High-resolution identification benchmark; no automatic publication."""
from collections import Counter
from difflib import SequenceMatcher
from pathlib import Path
import json,re,time
import cv2
import tournament_video_trial as trial
import tournament_selected as selected
import studio_spectator as board
from tournament_official import normalize

WORK=board.STATE/'FinalsCoverage'
SAMPLES=(246,261,281,461,505,585,650,750,840,930,1100,1255,1360,1520,1660,1800,1990,2190)
# Card-title banner bounds expressed in the publisher's 640x360 reference layout.
ZONES=((51,160,160,174),(481,160,592,175))

def cut(f,r):
    h,w=f.shape[:2]
    x,y,x2,y2=r
    return f[round(y*h/360):round(y2*h/360),round(x*w/640):round(x2*w/640)]

def identify(frame,reader,pools):
    hits=[]
    for side,zone in enumerate(ZONES):
        pix=cut(frame,zone)
        if pix.size==0:continue
        options=[]
        for variant in (pix,cv2.cvtColor(cv2.cvtColor(pix,cv2.COLOR_BGR2GRAY),cv2.COLOR_GRAY2BGR)):
            for text,conf in reader.text(variant,2,False):
                key=normalize(text)
                if len(key)<8 or conf<.68:continue
                ranked=sorted(((SequenceMatcher(None,key,k,autojunk=False).ratio(),k) for k in pools[side]),reverse=True)
                if not ranked:continue
                score,k=ranked[0]
                margin=score-(ranked[1][0] if len(ranked)>1 else 0)
                if score>=.88 and margin>=.12:
                    name,code=pools[side][k]
                    options.append((score,round(conf,3),name,code,text))
        if options:
            score,conf,name,code,text=max(options)
            hits.append({'side':side,'name':name,'code':code,'ocr':text,'confidence':conf,'name_similarity':round(score,3)})
    return hits

def read_at(cap,s):
    cap.set(cv2.CAP_PROP_POS_MSEC,s*1000)
    ok,frame=cap.read()
    return frame if ok else None

def run():
    cv2.setNumThreads(2)
    cache=board.load(board.STATE/'tournament-index.json',{})
    e=cache['official_pairs'][trial.PROFILE]
    ref='https://www.youtube.com/watch?v='+trial.SOURCE
    meta=selected.run_youtube(ref)
    if not trial.verify_title(e,meta):raise ValueError('source verification failed')
    fmts=[f for f in meta.get('formats',()) if f.get('format_id') in ('299','136','298') and trial.media_host(f.get('url',''))]
    fmts.sort(key=lambda f:f.get('height',0),reverse=True)
    result={'source':ref,'started':time.time(),'samples':[],'complete_replay':False}
    def write(**kwargs): 
        result.update(kwargs)
        board.atomic(WORK/'hd-recognition.json',json.dumps(result,ensure_ascii=False).encode('utf-8'))
    write(status='opening')
    for f in fmts:
        try:cap=board.vision.capture(f['url'])
        except (OSError,cv2.error):continue
        try:
            valid=read_at(cap,260)
            if valid is None or valid.shape[0]<720:continue
            write(status='analyzing',height=valid.shape[0])
            reader=board.vision.Reader(e,board.ROOT)
            pools=reader.known
            for s in SAMPLES:
                pair=[]
                for dt in (0,0.35):
                    frame=read_at(cap,s+dt)
                    if frame is None:break
                    pair.append(identify(frame,reader,pools))
                common=[]
                if len(pair)==2:
                    right={(x['side'],x['name']) for x in pair[-1]}
                    common=[x for x in pair[0] if (x['side'],x['name']) in right]
                result['samples'].append({'t':s,'confirmed_banner_candidates':common})
                write(status='analyzing')
            write(status='benchmark_finished',candidates=sum(len(s['confirmed_banner_candidates']) for s in result['samples']))
            return
        finally:cap.release()
    write(status='hd_decode_unavailable')
if __name__=='__main__':run()
