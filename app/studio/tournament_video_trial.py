
"""Proof of automatic video-to-board conversion; output is marked experimental."""
import json,os,re,sys,tempfile,time
from pathlib import Path
from urllib.parse import urlsplit
from urllib.request import Request,build_opener,HTTPRedirectHandler
import studio_spectator as board
import tournament_selected as selected

LIMIT=100*1024*1024
PROFILE='ycs-houston-2025'
SOURCE='sEv6nz29_Xo'
SAMPLES=25

def verify_title(event,meta):
    if not selected.title_match(event,meta) or not re.search(r'\bfinals?\b',meta.get('title',''),re.I):
        return False
    title=selected.normalized(meta['title'])
    players=[selected.normalized(d['player']).split() for d in event['decks']]
    return all(len(p)>=2 and re.search(r'\b'+re.escape(p[0])+r' (?:'+re.escape(p[-1])+r'|'+re.escape(p[-1][0])+r')\b',title) for p in players)

def find_video(event,request=selected.run_youtube):
    # Exact official upload fallback; search first by event and both players.
    q=event['title']+' Finals '+' vs '.join(' '.join(d['player'].split()[:1]) for d in event['decks'])
    hits=request('ytsearch5:'+q,True).get('entries') or []
    ids=[h.get('id','') for h in hits if h.get('channel_id') in selected.OFFICIAL]
    for v in dict.fromkeys([SOURCE]+ids[:4]):
        if not re.fullmatch(r'[A-Za-z0-9_-]{11}',v): continue
        url='https://www.youtube.com/watch?v='+v
        meta=request(url)
        if verify_title(event,meta) and meta.get('availability') in ('public','unlisted') and 60<int(meta.get('duration') or 0)<7200:
            return url,meta
    raise ValueError('no_confirmed_standalone_finals')

def media_host(url):
    p=urlsplit(url)
    return p.scheme=='https' and p.hostname and p.hostname.endswith('.googlevideo.com') and not (p.username or p.password) and p.port in (None,443)

def download(meta,path):
    class Redirect(HTTPRedirectHandler):
        def redirect_request(self,req,fp,code,msg,headers,newurl):
            if not media_host(newurl): raise ValueError('unexpected_media_host')
            return super().redirect_request(req,fp,code,msg,headers,newurl)
    opener=build_opener(Redirect())
    formats=[f for f in meta.get('formats',[]) if f.get('format_id') in ('18','134','136') and
             f.get('ext')=='mp4' and f.get('protocol')=='https' and media_host(f.get('url',''))]
    formats.sort(key=lambda f:('134','18','136').index(f['format_id']))
    if not formats:raise ValueError('no_supported_public_mp4')
    failures=[]
    for f in formats:
        try:
            url=f['url']; headers=f.get('http_headers',{})
            at=0; total=None; deadline=time.monotonic()+95
            with path.open('wb') as out:
                while total is None or at<total:
                    if time.monotonic()>deadline:raise TimeoutError('download_timeout')
                    end=min(LIMIT-1,at+4*1024*1024-1)
                    if end<at:raise ValueError('media_size_limit')
                    with opener.open(Request(url,headers={**headers,'Range':f'bytes={at}-{end}'}),timeout=10) as resp:
                        if resp.status==206:
                            part=re.fullmatch(r'bytes (\d+)-(\d+)/(\d+)',resp.headers.get('Content-Range',''))
                            if not part:raise ValueError('invalid_media_range')
                            a,b,size=map(int,part.groups())
                            if a!=at or not a<=b<size or (total is not None and total!=size):raise ValueError('media_gap')
                            count=b-a+1
                        elif resp.status==200 and at==0:
                            size=count=int(resp.headers.get('Content-Length','0'))
                        else:raise ValueError('unmatched_media_response')
                        if not 0<size<=LIMIT or count<1:raise ValueError('media_size_limit')
                        total=size
                        remain=count
                        while remain:
                            if time.monotonic()>deadline:raise TimeoutError('download_timeout')
                            block=resp.read(min(remain,256*1024))
                            if not block:raise ValueError('incomplete_media')
                            if at==0 and (len(block)<8 or block[4:8]!=b'ftyp'):raise ValueError('not_mp4')
                            out.write(block);at+=len(block);remain-=len(block)
            return at
        except (OSError,ValueError) as err:
            failures.append(str(getattr(err,'code',str(err)))[:60])
    raise OSError('public_media_unreadable:'+','.join(failures))

def analyze(path,event,duration):
    from cv2 import CAP_PROP_POS_MSEC,CAP_PROP_FPS
    reader=board.Reader(event)
    cap=board.vision.capture(str(path))
    try:
        fps=cap.get(CAP_PROP_FPS)
        if not 1<=fps<=120:raise ValueError('invalid_fps')
        best=0; first=None
        for t in range(20,min(duration-30,2400),40):
            frame=board.vision.at(cap,t)
            if frame is None:continue
            if reader.read(frame,t) is not None:
                first=t
                break
        if first is None:
            frame=board.vision.at(cap,45)
            if frame is None:raise ValueError('could_not_decode')
            # A decoded stream with a different layout must not generate a guessed board.
            return {'status':'layout_unverified','decoded':True,'frames':0},[]
        if not cap.set(CAP_PROP_POS_MSEC,first*1000):raise ValueError('seek_failed')
        seen=0; matched=0; rows=[]; last=None
        stride=round(fps)
        for i in range(stride*SAMPLES):
            if not cap.grab():break
            if i%stride:continue
            ok,frame=cap.retrieve()
            if not ok:break
            sec=first+i/fps
            seen+=1
            raw=reader.read(frame,sec)
            if raw is None:
                rows.append({'t':sec,'slots':[None]*20,'reveal':[None,None],'lp':[None,None],'mode':'gap'})
            else:
                matched+=1; rows.append(board.confirm(last,raw))
            last=raw
        slots=sum(x is not None for row in rows for x in row['slots'])
        reveals=sum(x is not None for row in rows for x in row['reveal'])
        ok=seen==SAMPLES and matched>=3 and (slots or reveals)
        return {'status':'partial_trial' if ok else 'no_verified_board_clip','decoded':True,
                'frames':seen,'matched':matched,'start':first,'duration_sampled':(seen-1)*stride/fps if seen else 0,
                'slot_observations':slots,'reveal_observations':reveals},rows if ok else []
    finally:cap.release()

def run(force=False):
    state=board.STATE
    cache=board.load(state/'tournament-index.json',{})
    event=cache.get('official_pairs',{}).get(PROFILE)
    if not event or len(event.get('decks',[]))!=2:return {}
    proof=cache.get('qualified_finals',{}).get(selected.key(event['title'],event['day']),{})
    if proof.get('players')!=[d['player'] for d in event['decks']] or proof.get('checked',0)<time.time()-86400:return {}
    record=state/'final-video-trial.json'
    old=board.load(record,{})
    if not force and (old.get('next',0)>time.time() or old.get('status')=='partial_trial'):return old
    status={'status':'searching','next':time.time()+3600}
    def save():board.atomic(record,json.dumps(status,ensure_ascii=False,indent=2).encode('utf-8'))
    save()
    try:
        url,meta=find_video(event)
        status.update(url=url,video=meta['id'],title=meta['title'],status='downloading')
        save()
        with tempfile.TemporaryDirectory(prefix='duel-final-video-') as tmp:
            media=Path(tmp)/'final.mp4'
            status.update(bytes=download(meta,media),status='converting')
            save()
            result,rows=analyze(media,event,meta['duration'])
        status.update(result)
        if rows:
            data={'schema':'duelstudio-video-trial-v1','source':url,'players':proof['players'],
                  'event':event['title'],'complete':False,'observations':rows}
            target=board.ROOT/'replay'/'Spectator'/'Trial'/(meta['id']+'.json')
            board.atomic(target,json.dumps(data,ensure_ascii=False).encode('utf-8'))
    except (OSError,ValueError,KeyError,RuntimeError,board.cv2.error) as err:
        status.update(failed_stage=status['status'],status='failed',reason=str(err)[:160])
    save()
    return status

def auto(force=False):
    import msvcrt
    board.STATE.mkdir(parents=True,exist_ok=True)
    with open(board.STATE/'final-video-trial.lock','a+b') as lock:
        if not lock.seek(0,2):lock.write(b'0');lock.flush()
        lock.seek(0)
        try:msvcrt.locking(lock.fileno(),msvcrt.LK_NBLCK,1)
        except OSError:return {}
        try:return run(force)
        finally:
            lock.seek(0)
            msvcrt.locking(lock.fileno(),msvcrt.LK_UNLCK,1)

if __name__=='__main__':
    print(json.dumps(auto('--test-now' in sys.argv),ensure_ascii=False))
