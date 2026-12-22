"""Automated public-evidence reconstruction. DSR is not a native YRP."""
import hashlib,json,os,re,subprocess,sys,time
from collections import Counter
from pathlib import Path
import cv2
import numpy as np
from tournament_sync import atomic
import spectator_reader as vision

PROFILE='ycs-houston-2025'
STUDIO=Path(__file__).parent
ROOT=STUDIO.parent
STATE=(Path(__file__).resolve().parents[2]/'使用者資料')
PACKS=ROOT/'replay'/'Spectator'
KEY=PROFILE
# The broadcast rotates the real mat ninety degrees. Calibrate zone centers,
# not the recorded game actions. Coordinates refer to the rectified 400x300 mat.
XS=(94,147,200,252,305)
YS=(48,98,195,247)
CORNERS=np.float32([[172,8],[466,9],[464,317],[174,316]])
TARGET=np.float32([[0,0],[299,0],[299,299],[0,299]])
TRANSFORM=cv2.getPerspectiveTransform(CORNERS,TARGET)
def load(path,default):
    try: return json.loads(path.read_text(encoding='utf-8'))
    except (ValueError,OSError): return default
def image(path):
    try: return cv2.imdecode(np.fromfile(path,dtype=np.uint8),cv2.IMREAD_COLOR)
    except OSError: return None
def code_path(code,studio=STUDIO):
    if not isinstance(code,str) or not re.fullmatch(r'[0-9]{1,9}',code) or int(code)<1: return None
    for p in (studio.parent/'pics'/f'{int(code)}.jpg',studio/'card-reference'/f'{int(code)}.jpg'):
        if p.is_file(): return p
    return None
def mat_of(frame):
    normalized=cv2.resize(frame,(640,360),interpolation=cv2.INTER_AREA)
    mat=cv2.warpPerspective(normalized,TRANSFORM,(300,300))
    return cv2.resize(cv2.rotate(mat,cv2.ROTATE_90_COUNTERCLOCKWISE),(400,300))
def unknown_slot(patch):
    # Positive rectangle evidence only. A quiet/uncertain zone returns None,
    # not an assertion that it was empty. Preserve uncertainty on camera cuts.
    gray=cv2.cvtColor(patch,cv2.COLOR_BGR2GRAY)
    fg=(gray>=107).astype(np.uint8)*255
    fg=cv2.morphologyEx(fg,cv2.MORPH_CLOSE,np.ones((3,3),np.uint8))
    n,_,stats,_=cv2.connectedComponentsWithStats(fg)
    h,w=gray.shape
    for x,y,ww,hh,a in stats[1:n]:
        if not(16<=ww<=w-1 and 15<=hh<=h-1 and a>=270 and .58<=ww/hh<=2.25):continue
        if not (abs(x+ww/2-w/2)<=10 and abs(y+hh/2-h/2)<=10):continue
        if a/(ww*hh)<.62: continue
        if x<=1 and y<=1: continue
        return {'state':'back'}
    return None
class Reader:
    def __init__(self,event,studio=STUDIO):
        self.event=event
        self.studio=studio
        self.raw=vision.Reader(event,studio.parent)
        self.cards={}
        for d in event['decks']:
            for _,_,name,code in d['cards']:
                p=code_path(code,studio)
                if p is None or code in self.cards: continue
                im=image(p)
                if im is None: continue
                h,w=im.shape[:2]
                art=im[int(h*.21):int(h*.63),int(w*.14):int(w*.86)]
                self.cards[code]=(name,cv2.resize(art,(16,16)))
    def visible_in_slot(self,p,artset):
        if not artset or p.size==0:return None
        corners=[]
        h,w=p.shape[:2]
        for xx in (-5,0,5):
            for yy in (-6,0,6):
                for rot in (0,1,2,3):
                    cut=p[h//2+yy-6:h//2+yy+8,w//2+xx-7:w//2+xx+8]
                    if cut.size==0: continue
                    corners.append(cv2.resize(np.rot90(cut,rot).copy(),(16,16)).astype(np.float32))
        if not corners:return None
        scores=[]
        for code in artset:
            if code not in self.cards: continue
            name,ref=self.cards[code]
            ref=ref.astype(np.float32)
            score=max(float(cv2.matchTemplate(thumb,ref,cv2.TM_CCOEFF_NORMED)[0,0]) for thumb in corners)
            scores.append((score,name,code))
        scores.sort(reverse=True)
        if len(scores)>=2 and scores[0][0]>=.88 and scores[0][0]-scores[1][0]>=.16:
            _,name,code=scores[0]
            return {'state':'face','name':name,'code':code}
        return None
    def read(self,frame,sec,sparse=False):
        hud=self.raw.observe(frame)
        if hud is None: return None
        mat=mat_of(frame)
        reveals=[{'state':'face','name':v[0],'code':v[1]} if v else None for v in hud['reveal']]
        permitted={v['code'] for v in reveals if v}
        # Weak positives are not shown. A recognized broadcast popup is shown
        # beside the mat; only direct slot evidence permits a face in a zone.
        slots=[]
        for y in YS:
            for x in XS:
                p=mat[y-19:y+20,x-19:x+20]
                occ=unknown_slot(p)
                known=self.visible_in_slot(p,permitted) if occ else None
                slots.append(known or occ)
        return {'t':round(float(sec),2),'slots':slots,'reveal':reveals,
                'lp':[None,None] if sparse else hud['lp'],'mode':'sparse' if sparse else 'run'}

def confirm(a,b):
    """Require persistence in continuous video; do not carry stale facts across cuts."""
    if b is None:return None
    if a is None:return dict(b,slots=[None]*20,reveal=[None,None],lp=[None,None])
    def safe(x,y):
        if x==y:return y
        if isinstance(x,dict) and isinstance(y,dict):
            return {'state':'back'} if x.get('state') in ('face','back') and y.get('state') in ('face','back') else None
        return None
    return dict(b,slots=[safe(x,y) for x,y in zip(a['slots'],b['slots'])],
                reveal=[x if x==y else None for x,y in zip(a['reveal'],b['reveal'])],
                lp=[x if x==y else None for x,y in zip(a['lp'],b['lp'])])

def windows(c,reader,start,budget):
    fps=c.get(cv2.CAP_PROP_FPS)
    if not 1<=fps<=120: raise ValueError('Unsupported input fps')
    c.set(cv2.CAP_PROP_POS_MSEC,start*1000)
    stride=max(1,round(fps))
    last=None
    frames=[]
    seen=0
    for i in range(int(fps*budget)):
        if not c.grab():break
        if i%stride:continue
        ok,raw=c.retrieve()
        if not ok:continue
        sec=c.get(cv2.CAP_PROP_POS_MSEC)/1000 or start+i/fps
        seen=max(seen,sec)
        now=reader.read(raw,sec)
        if now is None and last is not None:
            frames.append({'t':sec,'slots':[None]*20,'reveal':[None,None],'lp':[None,None],'mode':'gap'})
        elif now is not None:
            checked=confirm(last,now)
            if not frames or any(checked[k]!=frames[-1][k] for k in ('slots','reveal','lp','mode')):
                frames.append(checked)
        last=now
    return frames,seen

def draw_back(canvas,x,y,w,h):
    # Neutral card back. No guess at owner, actual sleeve or face.
    cv2.rectangle(canvas,(x,y),(x+w-1,y+h-1),(24,24,29),-1)
    cv2.rectangle(canvas,(x+2,y+2),(x+w-3,y+h-3),(76,115,151),1)
    cv2.ellipse(canvas,(x+w//2,y+h//2),(max(2,w//4),max(2,h//3)),0,0,360,(83,62,52),-1,cv2.LINE_AA)
    cv2.ellipse(canvas,(x+w//2,y+h//2),(max(2,w//7),max(2,h//5)),0,0,360,(39,34,37),-1,cv2.LINE_AA)
def draw_card(canvas,x,y,w,h,item,studio):
    if not item:return
    if item['state']=='face':
        p=code_path(item.get('code'),studio)
        im=image(p) if p else None
        if im is not None:
            canvas[y:y+h,x:x+w]=cv2.resize(im,(w,h),interpolation=cv2.INTER_AREA)
            return
    draw_back(canvas,x,y,w,h)
def render(row,studio=STUDIO):
    canvas=np.zeros((290,776,3),np.uint8); canvas[:]=(22,17,25)
    cv2.rectangle(canvas,(154,5),(622,284),(53,31,43),-1)
    cv2.rectangle(canvas,(154,5),(622,284),(105,78,114),1)
    cv2.line(canvas,(154,145),(621,145),(110,83,128),1,cv2.LINE_AA)
    for j,y in enumerate((39,98,192,251)):
        for i,x in enumerate((218,303,388,473,558)):
            border=(136,86,122) if j<2 else (145,107,66)
            cv2.rectangle(canvas,(x-24,y-28),(x+24,y+28),border,1,cv2.LINE_AA)
            draw_card(canvas,x-19,y-25,38,50,row['slots'][j*5+i],studio)
    for side,item in enumerate(row['reveal']):
        x=27 if side==0 else 651
        cv2.rectangle(canvas,(x-5,65),(x+102,207),(102,75,111),1,cv2.LINE_AA)
        draw_card(canvas,x,70,98,133,item,studio)
    return canvas

def merge(old,new):
    out={round(x['t']*2):x for x in old}
    for r in new:
        k=round(r['t']*2)
        if k not in out or (out[k]['mode']=='sparse' and r['mode']!='sparse'): out[k]=r
    return [out[k] for k in sorted(out)][:5400]
def safe(s):return ' '.join(str(s or '').split()).replace('|','／')[:180]
def timecode(t):
    n=max(0,int(t));return f'{n//3600}:{n//60%60:02}:{n%60:02}'
def publish(e,rows,root=ROOT,studio=STUDIO,details=''):
    target=root/'replay'/'Spectator'
    frames=target/'frames'
    before=load(target/f'{KEY}.dsr',{}).get('observations',[])
    joined=merge(before,rows)
    if not joined:return 0
    common={'schema':'duelstudio-spectator-v1','source':e['video'],'event':e['title'],
            'players':[d['player'] for d in e['decks']],'observations':joined}
    if joined!=before:
        atomic(target/f'{KEY}.dsr',json.dumps(common,ensure_ascii=False,separators=(',',':')).encode('utf-8'))
    text=[safe(e['title'])+'｜'+(details or '部分觀戰資料')+'｜'+str(len(joined))+' 格，缺段不補畫']
    for row in joined:
        state=json.dumps([row['slots'],row['reveal']],sort_keys=True,ensure_ascii=False)
        # Reuse identical board images across events and automatic retries.
        digest=hashlib.sha256(('1'+state).encode('utf-8')).hexdigest()[:24]
        name=f'dsr-{digest}.jpg'
        dst=frames/name
        if not dst.exists():
            ok,data=cv2.imencode('.jpg',render(row,studio),[cv2.IMWRITE_JPEG_QUALITY,90])
            if not ok:continue
            atomic(dst,data.tobytes())
        text.append('\t'.join([name,str(int(row['t']*1000)),timecode(row['t']),row['mode'],
                              str(row['lp'][0]) if row['lp'][0] is not None else '?',
                              str(row['lp'][1]) if row['lp'][1] is not None else '?',
                              safe(e['decks'][0]['player']),safe(e['decks'][1]['player'])]))
    body='\n'.join(text).encode('utf-8')
    view=target/f'{KEY}.tsv'
    if not view.exists() or view.read_bytes()!=body:atomic(view,body)
    return len(joined)

def run_job():
    cache=load(STATE/'tournament-index.json',{})
    e=cache.get('official_pairs',{}).get(KEY)
    if not e or e.get('video')!='zW8zR1ro00E' or len(e.get('decks',[]))!=2:return
    ledger=STATE/'spectator-jobs.json'
    jobs=load(ledger,{})
    state=jobs.get(KEY,{})
    now=time.time()
    if state.get('next',0)>now:return
    state.update(status='checking',next=now+3300)
    jobs[KEY]=state
    atomic(ledger,json.dumps(jobs,ensure_ascii=False).encode())
    seed=STUDIO/'spectator-evidence.json'
    cached=load(seed,{})
    if cached.get('video')==e['video'] and cached.get('observations'):
        publish(e,cached['observations'],details='官方抽樣・不連續')
    try:
        source,uri,duration=vision.public_stream(e['video'])
        reader=Reader(e)
        cap=vision.capture(uri)
        try:
            start=int(state.get('cursor') or vision.find_focus(cap,reader.raw,duration))
            rows,end=windows(cap,reader,start,75)
        finally:cap.release()
        if end<=start:
            raise ValueError('No sequential frames could be decoded')
        if rows:
            publish(e,rows,details='自動累積・非完整比賽')
            state.update(cursor=int(end)+1,status='partial')
        else:
            state.update(cursor=min(int(end)+1,duration-1),status='awaiting_clear_view')
    except (OSError,ValueError,KeyError,RuntimeError,subprocess.SubprocessError,cv2.error):
        state['status']='waiting_for_readable_frames'
    jobs[KEY]=state
    atomic(ledger,json.dumps(jobs,ensure_ascii=False).encode())

def auto():
    import msvcrt
    STATE.mkdir(parents=True,exist_ok=True)
    with open(STATE/'spectator-worker.lock','a+b') as f:
        if not f.seek(0,2):f.write(b'0');f.flush()
        f.seek(0)
        try:msvcrt.locking(f.fileno(),msvcrt.LK_NBLCK,1)
        except OSError:return
        try:run_job()
        finally:
            f.seek(0)
            msvcrt.locking(f.fileno(),msvcrt.LK_UNLCK,1)

if __name__=='__main__':
    auto()
