
"""Full-duration observation pass; deliberately not a native replay exporter."""
from pathlib import Path
import json,os,sys,time
import cv2
import numpy as np
import tournament_video_trial as trial
import studio_spectator as board
import tournament_selected as selected

def as_json(path, obj):
    board.atomic(path,json.dumps(obj,ensure_ascii=False,separators=(',',':')).encode('utf-8'))

def captions(raw, frame):
    f=cv2.resize(frame,(640,360),interpolation=cv2.INTER_AREA)
    return all(raw.short[i] and raw.short[i] in raw.caption(f,i) for i in range(2))

def find_anchor(cap,raw,duration):
    local=board.load(board.STATE/'final-video-trial.json',{})
    start=local.get('start') if local.get('status')=='partial_trial' else None
    points=list(range(90,min(duration,1200),35))
    if type(start) is int and local.get('video')==trial.SOURCE:points.insert(0,start)
    for s in points:
        image=board.vision.at(cap,s)
        if image is not None and captions(raw,image):return s,image
    raise ValueError('no_verified_two_player_camera_anchor')

def name_patches(frame):
    norm=cv2.resize(frame,(640,360),interpolation=cv2.INTER_AREA)
    return [cv2.cvtColor(board.vision.crop(norm,b),cv2.COLOR_BGR2GRAY) for b in board.vision.RECTS['names']]

def same_camera(frame, anchor):
    matches=[float(cv2.matchTemplate(c,t,cv2.TM_CCOEFF_NORMED)[0,0]) for c,t in zip(name_patches(frame),anchor)]
    return min(matches)>=.86

def sample_block(cap,begin,end,reader,anchor):
    fps=cap.get(cv2.CAP_PROP_FPS)
    if not 1<=fps<=120:raise ValueError('invalid_source_fps')
    begin_frame=round(begin*fps)
    if not cap.set(cv2.CAP_PROP_POS_FRAMES,begin_frame):raise ValueError('cannot_seek_block')
    rows=[]
    prev=None
    prior_feature=None
    prior_rich=None
    for sec in range(begin,end):
        frameid=round(sec*fps)
        at=round(cap.get(cv2.CAP_PROP_POS_FRAMES))
        if not frameid-2<=at<=frameid:
            if at>frameid or frameid-at>2*fps:
                if not cap.set(cv2.CAP_PROP_POS_FRAMES,frameid):raise ValueError('cannot_seek_sample')
        while round(cap.get(cv2.CAP_PROP_POS_FRAMES))<frameid:
            if not cap.grab():break
        ok,frame=cap.read()
        if not ok:
            # Do not treat an unreadable video interval as empty field.
            rows.append(dict(t=sec,video=False,camera=False,slots=[None]*20,reveal=[None,None],lp=[None,None]))
            prev=prior_feature=prior_rich=None
            continue
        if not same_camera(frame,anchor):
            rows.append(dict(t=sec,video=True,camera=False,slots=[None]*20,reveal=[None,None],lp=[None,None]))
            prev=prior_feature=prior_rich=None
            continue
        # Visible name areas are matched to a verified camera anchor; immediately
        # re-check both names with OCR periodically. Never identify hidden cards.
        if (sec%12==0 or prior_feature is None) and not captions(reader.raw,frame):
            rows.append(dict(t=sec,video=True,camera=False,slots=[None]*20,reveal=[None,None],lp=[None,None]))
            prev=prior_feature=prior_rich=None
            continue
        mat=board.mat_of(frame)
        slots=[board.unknown_slot(mat[y-19:y+20,x-19:x+20]) for y in board.YS for x in board.XS]
        feature=cv2.resize(mat,(45,34),interpolation=cv2.INTER_AREA)
        diff=255 if prior_feature is None else float(np.abs(feature.astype(np.int16)-prior_feature.astype(np.int16)).mean())
        if (sec%8==0 or diff>=11) and same_camera(frame,anchor):
            rich=reader.read(frame,sec)
            prior_rich=rich if rich is not None else None
        else:
            prior_rich=None
        raw={'t':sec,'slots':slots,'reveal':[None,None],'lp':[None,None],'mode':'run'}
        if prior_rich is not None:
            raw=prior_rich
        # Allow no inherited evidence across unknown timestamps.
        row=board.confirm(prev,raw)
        if prior_rich is not None:
            row['reveal']=prior_rich['reveal']
            row['lp']=prior_rich['lp']
        rows.append(dict(row,video=True,camera=True))
        prior_feature=feature;prev=raw
    return rows

def run():
    source_state=board.load(board.STATE/'tournament-index.json',{})
    event=source_state.get('official_pairs',{}).get(trial.PROFILE)
    if not event:raise ValueError('no_verified_pair')
    k=selected.key(event['title'],event['day'])
    proof=source_state.get('qualified_finals',{}).get(k,{})
    players=[d['player'] for d in event['decks']]
    if proof.get('players')!=players:raise ValueError('no_verified_video_and_pair')
    work=board.STATE/'FinalsCoverage'
    work.mkdir(parents=True,exist_ok=True)
    status_file=work/'status.json'
    status={'phase':'starting','ugc_replay_complete':False,'updated':time.time()}
    def save(**kwargs):
        status.update(kwargs,updated=time.time())
        as_json(status_file,status)
    save()
    try:
        cv2.setNumThreads(2)
        url,meta=trial.find_video(event)
        duration=int(meta['duration']); video=meta['id']
        cache=work/video
        cache.mkdir(exist_ok=True)
        media=cache/'source.mp4'
        progress=board.load(cache/'download.json',{})
        if not media.is_file() or media.stat().st_size!=progress.get('bytes'):
            save(phase='downloading',video=video,source=url,duration=duration)
            part=cache/'source.partial'
            n=trial.download(meta,part)
            os.replace(part,media)
            as_json(cache/'download.json',{'bytes':n,'source':url})
        reader=board.Reader(event)
        cap=board.vision.capture(str(media))
        try:
            anchor_time,anchor_img=find_anchor(cap,reader.raw,duration)
            anchor=name_patches(anchor_img)
            totals=dict(samples=0,decoded=0,overhead=0,occupied=0,identified=0,unseen=0)
            step=60
            for start in range(0,duration,step):
                end=min(start+step,duration)
                fname=cache/f'block-{start:05d}.json'
                block=board.load(fname,{})
                rows=block.get('samples',[])
                if block.get('video')!=video or block.get('schema')!=1 or len(rows)!=end-start:
                    rows=sample_block(cap,start,end,reader,anchor)
                    as_json(fname,dict(schema=1,video=video,source=url,samples=rows))
                totals['samples']+=len(rows)
                totals['decoded']+=sum(bool(r['video']) for r in rows)
                totals['overhead']+=sum(bool(r['camera']) for r in rows)
                totals['unseen']+=sum(not r['camera'] for r in rows)
                totals['occupied']+=sum(p is not None for r in rows for p in r['slots'])
                totals['identified']+=sum(bool(p and p.get('state')=='face') for r in rows for p in r['slots'])
                save(phase='analyzing',video=video,source=url,duration=duration,scanned=end,totals=totals)
        finally:
            cap.release()
        # This checkpoint means the input was examined, not that a playable
        # public timeline (let alone a core-backed replay) was reconstructed.
        save(phase='coverage_scanned',scanned=duration,reason='unverified_actions_and_hidden_state')
    except Exception as err:
        save(phase='blocked',reason=type(err).__name__+': '+str(err)[:150])
        raise

def auto():
    import msvcrt
    Path(board.STATE).mkdir(parents=True,exist_ok=True)
    with open(board.STATE/'final-video-full.lock','a+b') as lock:
        if not lock.seek(0,2):lock.write(b'0');lock.flush()
        lock.seek(0)
        try:msvcrt.locking(lock.fileno(),msvcrt.LK_NBLCK,1)
        except OSError:return
        try:run()
        finally:
            lock.seek(0)
            msvcrt.locking(lock.fileno(),msvcrt.LK_UNLCK,1)

if __name__=='__main__':
    auto()
