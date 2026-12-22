"""Automatic observation prototype for one verified broadcast layout, not an EDOPro replay."""
import argparse, json, os, re, subprocess, sys
from collections import Counter, deque
from pathlib import Path
from urllib.parse import urlsplit
import cv2
import numpy as np

ROOT=Path(__file__).resolve().parents[1]
DEP=Path(__file__).parent/'vision-deps'
if DEP.is_dir(): sys.path.insert(0,str(DEP))
from rapidocr_onnxruntime import RapidOCR
from tournament_official import normalize

# Coordinates are in a 640x360 frame. These are broadcast interface regions,
# not the timestamps or identities of individual game actions.
PROFILE='ycs-houston-2025'
RECTS={
    'names':[(30,49,162,69),(483,49,622,69)],
    'life':[(273,10,300,20),(337,10,365,20)],
    'reveal':[(50,148,160,308),(483,148,595,308)],
}
def crop(img,r):
    x,y,x2,y2=r
    return img[y:y2,x:x2]
def clean(value):
    return ' '.join(str(value or '').split())
def timecode(sec):
    sec=max(0,int(sec))
    return f'{sec//3600}:{sec//60%60:02}:{sec%60:02}'

def public_stream(video):
    if not re.fullmatch(r'[A-Za-z0-9_-]{11}',video): raise ValueError('不支援的影片識別碼')
    source=f'https://www.youtube.com/watch?v={video}'
    raw=subprocess.check_output([sys.executable,'-m','yt_dlp','--ignore-config','--no-playlist',
        '--socket-timeout','10','--extractor-retries','0','--retries','0','-f','18',
        '--dump-single-json',source],text=True,encoding='utf-8',timeout=40)
    meta=json.loads(raw)
    uri=urlsplit(meta['url'])
    if (meta.get('id')!=video or meta.get('channel')!='Official Yu-Gi-Oh! TRADING CARD GAME'
        or uri.scheme!='https' or not (uri.hostname or '').endswith('.googlevideo.com')):
        raise ValueError('不是此轉播來源的可讀取官方影片')
    return source,meta['url'],int(meta['duration'])

class Reader:
    def __init__(self, event, root):
        self.ocr=RapidOCR(intra_op_num_threads=2,inter_op_num_threads=1)
        self.player=[d['player'] for d in event['decks']]
        self.short=[]
        self.known=[]
        self.templates={}
        for d in event['decks']:
            words=d['player'].split()
            self.short.append(normalize(words[0]+words[-1][:1]))
            items={}
            for _,_,name,code in d['cards']:
                if normalize(name): items[normalize(name)]=(name, code if str(code).isdecimal() else '')
            self.known.append(items)
            for name,code in items.values():
                if not code or int(code)==0 or code in self.templates: continue
                file=root/'pics'/f'{int(code)}.jpg'
                if not file.is_file(): file=Path(__file__).parent/'card-reference'/f'{int(code)}.jpg'
                if not file.is_file(): continue
                im=cv2.imdecode(np.fromfile(file,dtype=np.uint8),cv2.IMREAD_COLOR)
                if im is None: continue
                h,w=im.shape[:2]
                patch=im[int(h*.21):int(h*.64),int(w*.14):int(w*.86)]
                self.templates[code]=(name, cv2.resize(patch,(30,30)).astype(np.float32))
    def text(self,patch,scale=3,detect=False):
        if patch.size==0: return []
        enlarged=cv2.resize(patch,None,fx=scale,fy=scale,interpolation=cv2.INTER_CUBIC)
        result,_=self.ocr(enlarged,use_det=detect,use_cls=False,use_rec=True)
        return [(r[-2],float(r[-1])) for r in (result or []) if isinstance(r,(tuple,list)) and len(r)>=2 and isinstance(r[-2],str)]
    def caption(self,frame,side):
        pixels=crop(frame,RECTS['names'][side])
        return normalize(''.join(str(a[0]) for a in self.text(pixels) if a[1]>=.52))
    def life(self,frame,side):
        p=crop(frame,RECTS['life'][side])
        # Keep both readings only when there is a confident digit observation.
        p=p.astype(np.float32)
        channel=(p[:,:,0]+p[:,:,1])*.5-p[:,:,2] if side==0 else p[:,:,2]-(p[:,:,0]+p[:,:,1])*.5
        p=cv2.normalize(channel,None,0,255,cv2.NORM_MINMAX).astype(np.uint8)
        for variant in (p,cv2.threshold(p,0,255,cv2.THRESH_BINARY+cv2.THRESH_OTSU)[1]):
            image=cv2.copyMakeBorder(variant,2,2,2,2,cv2.BORDER_CONSTANT,value=0)
            for txt,score in self.text(cv2.cvtColor(image,cv2.COLOR_GRAY2BGR),6):
                v=re.sub(r'[\s,]','',txt)
                if score>=.80 and re.fullmatch(r'\d{1,5}',v) and int(v)<=30000:
                    return int(v)
        return None
    def visible(self,frame,side):
        p=crop(frame,RECTS['reveal'][side])
        # Stable enough for the large broadcast popup; explicitly not an activation.
        band=p[:28,:]
        out=[]
        for txt,score in self.text(band,3,True):
            if score>=.72: out.append(txt)
        if out:
            key=normalize(' '.join(out))
            exact=self.known[side].get(key)
            if exact: return exact
        # Compare the artwork area against actual local card images. Require
        # both a close match and separation from the next card.
        h,w=p.shape[:2]
        ranked=[]
        for code,(name,ref) in self.templates.items():
            scores=[]
            for ox in (-6,-3,0,3,6):
                for oy in (-8,-4,0,4,8):
                    patch=p[int(h*.21)+oy:int(h*.64)+oy,int(w*.16)+ox:int(w*.84)+ox]
                    thumb=cv2.resize(patch,(30,30)).astype(np.float32)
                    if float(thumb.std())<15: continue
                    values=[float(cv2.matchTemplate(thumb[:,:,i],ref[:,:,i],cv2.TM_CCOEFF_NORMED)[0,0]) for i in range(3)]
                    scores.append(sum(values)/3)
            if scores: ranked.append((max(scores),name,code))
        ranked.sort(reverse=True)
        if len(ranked)>=2 and ranked[0][0]>=.73 and ranked[0][0]-ranked[1][0]>=.23:
            return ranked[0][1:]
        return None
    def observe(self,frame):
        f=cv2.resize(frame,(640,360),interpolation=cv2.INTER_AREA)
        names=[self.caption(f,i) for i in range(2)]
        if not all(self.short[i] and self.short[i] in names[i] for i in range(2)):
            return None
        return dict(names=self.player,lp=[self.life(f,i) for i in range(2)],
                    reveal=[self.visible(f,i) for i in range(2)])

def capture(path):
    c=cv2.VideoCapture(path,cv2.CAP_FFMPEG,[cv2.CAP_PROP_OPEN_TIMEOUT_MSEC,14000,cv2.CAP_PROP_READ_TIMEOUT_MSEC,14000])
    if not c.isOpened(): raise OSError('無法讀取影片影格')
    return c

def at(c,second):
    c.set(cv2.CAP_PROP_POS_MSEC,1000*second)
    ok,frame=c.read()
    return frame if ok else None

def find_focus(c,reader,duration):
    # Late rounds: locate a camera shot with both confirmed finalist captions.
    # Search backwards to avoid treating other feature matches as this pairing.
    for sec in range(max(0,duration-50*60),duration-1,75):
        frame=at(c,sec)
        if frame is not None and reader.observe(frame) is not None:
            return sec
    raise ValueError('找不到同時顯示雙方姓名的焦點桌畫面')

def sample(c,reader,start,seconds):
    fps=c.get(cv2.CAP_PROP_FPS) or 30
    if fps<1 or fps>120: raise ValueError('影片幀率不受支援')
    c.set(cv2.CAP_PROP_POS_MSEC,start*1000)
    gap=max(1,round(fps*1.5))
    last=None
    observations=[]
    lp_window=[deque(maxlen=3) for _ in (0,1)]
    card_window=[deque(maxlen=2) for _ in (0,1)]
    for frame_no in range(int(fps*seconds)):
        if not c.grab(): break
        if frame_no%gap: continue
        ok,frame=c.retrieve()
        if not ok: continue
        stamp=c.get(cv2.CAP_PROP_POS_MSEC)/1000 or start+frame_no/fps
        s=reader.observe(frame)
        if s is not None:
            for i in (0,1):
                lp_window[i].append(s['lp'][i])
                votes=Counter(lp_window[i])
                s['lp'][i]=next((v for v,n in votes.items() if v is not None and n>=2),None)
                card_window[i].append(s['reveal'][i])
                if len(card_window[i])<2 or card_window[i][0]!=card_window[i][1]: s['reveal'][i]=None
            status=(tuple(s['lp']),tuple(s['reveal']))
            if status==last: continue
            last=status
            observations.append(dict(second=round(stamp,1),lp=s['lp'],reveal=s['reveal']))
        elif last is not None:
            last=None
            for w in lp_window+card_window: w.clear()
            observations.append(dict(second=round(stamp,1),lp=[None,None],reveal=[None,None]))
    if not observations: raise ValueError('這段影片沒有可驗證的觀戰畫面')
    return observations

def as_lines(event,source,start,seconds,rows):
    def lp(n): return '未辨識' if n is None else str(n)
    title=f"{event['title']}｜影片觀戰試驗｜{timecode(start)} 起約 {seconds} 秒"
    yield title
    for item in rows:
        a,b=event['decks']
        details=[]
        if all(x is None for x in item['lp']+item['reveal']): details.append('目前無可確認的生命值或亮牌')
        for i,r in enumerate(item['reveal']):
            if r: details.append(f'{event["decks"][i]["player"]}｜轉播亮牌：{r[0]}')
        yield '\t'.join([timecode(item['second']),str(int(item['second'])),clean(a['player']),lp(item['lp'][0]),
                        clean(b['player']),lp(item['lp'][1]),'；'.join(details),source])

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('output',type=Path)
    parser.add_argument('profile')
    parser.add_argument('--start',type=int)
    parser.add_argument('--seconds',type=int,default=90)
    parser.add_argument('--file',type=Path)
    args=parser.parse_args()
    try:
        if args.profile!=PROFILE or not 15<=args.seconds<=180: raise ValueError('目前只支援已驗證過版面的短段試驗')
        state=(Path(__file__).resolve().parents[2]/'使用者資料')/'tournament-index.json'
        event=json.loads(state.read_text(encoding='utf-8'))['official_pairs'][args.profile]
        reader=Reader(event,ROOT)
        if args.file is None:
            source,uri,duration=public_stream(event['video'])
        else:
            source=''
            uri,duration=str(args.file),0

        c=capture(uri)
        try:
            if args.file is not None and duration==0:
                fps=c.get(cv2.CAP_PROP_FPS)
                duration=int(c.get(cv2.CAP_PROP_FRAME_COUNT)/fps) if fps>0 else 0
            start=(find_focus(c,reader,duration) if duration>1800 else 0) if args.start is None else args.start
            rows=sample(c,reader,start,args.seconds)
        finally:
            c.release()
        output='\n'.join(as_lines(event,source,start,args.seconds,rows))
    except (OSError,ValueError,KeyError,RuntimeError,subprocess.SubprocessError,cv2.error) as err:
        output='辨識未完成：'+clean(err)[:150]
        cache=Path(__file__).parent/'official-sampled-observations.tsv'
        if args.file is None and args.profile==PROFILE and cache.is_file():
            output=cache.read_text(encoding='utf-8')
    args.output.write_text(output,encoding='utf-8')
if __name__=='__main__': main()
