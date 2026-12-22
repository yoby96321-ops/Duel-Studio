import sys,os,threading,subprocess as sp,tempfile,queue,shutil,json,base64,random,time,traceback,hashlib,re
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
from duels import base,pool,tests,lookup,ENEMIES,ROOT
Q=ROOT/'使用者資料/NPC20Routes'
sys.path.insert(0,str(ROOT/'執行環境/studio'))
import studio_train as tr,studio_routes as routes,study
from tournament_analysis import verify_replay
from event_decks import replay_decks
W=tr.OUT/'Runtime2026'
BOT=Q/'engine/test'
DBS=tr.databases()
DB=base64.b64encode(json.dumps(list(map(str,DBS))).encode()).decode()
names={n:n for n in ENEMIES}
profiles={n:"AI_"+n for n in ENEMIES}
flags=sp.CREATE_NO_WINDOW
def read(p):return json.loads(p.read_text(encoding='utf8'))
class Lab:
    def __init__(self):
        self.proc=sp.Popen([str(BOT/'LabBot.exe'),'AssetPath=.','DbPaths='+DB],cwd=BOT,stdin=sp.PIPE,stdout=sp.PIPE,stderr=sp.STDOUT,creationflags=flags,env=dict(os.environ,NPC_BENCH='1',STUDIO_ROUTE_LOG='1'))
        self.queue=queue.Queue()
        threading.Thread(target=self.pump,daemon=True).start()
        self.until('LAB_READY')
    def pump(self):
        for line in self.proc.stdout:self.queue.put(line.decode('utf8','replace').strip())
        self.queue.put(None)
    def until(self,mark):
        start=time.monotonic()
        out=[]
        while True:
            try:l=self.queue.get(timeout=max(.02,18-time.monotonic()+start))
            except queue.Empty:raise RuntimeError((mark,'timeout',out[-9:]))
            if l is None:raise RuntimeError((mark,'exit',out[-9:]))
            if l==mark:return out
            out.append(l)
    def go(self,args):
        self.proc.stdin.write(('\t'.join(args)+'\n').encode('utf8'));self.proc.stdin.flush()
    def stop(self):
        if self.proc.poll() is None:self.proc.terminate()
        self.proc.wait()
class Arena:
    def __init__(self):
        self.tmp=tempfile.TemporaryDirectory(dir=Q,prefix='lab-')
        self.work=Path(self.tmp.name)
        self.host=self.work/'host'
        shutil.copytree(tr.HOST,self.host)
        for d in DBS:shutil.copy2(d,self.host/'expansions'/d.name)
        self.replay=self.host/'result.yrpX'
        self.bots=[]
    def reset(self):
        for b in self.bots:b.stop()
        self.bots=[]
    def duel(self,ids,seed,first,mode,port,save=None):
        while len(self.bots)<2:self.bots.append(Lab())
        rng=random.Random(seed)
        zs=[]
        for i,k in enumerate(ids):
            z=[a.copy() for a in pool[k]]
            rng.shuffle(z[0])
            if i==0 and mode: z[0][0]=mode
            # Second half of exploration only: rotate an existing Ash into
            # the opening five. Do not add cards to the specialist decks.
            if mode=='train' and seed>=5000000+1200*31:
                ash=next((j for j,x in enumerate(z[0]) if x in (14558127,14558128)),None)
                if ash is not None:z[0][0],z[0][ash]=z[0][ash],z[0][0]
            zs.append(z)
            path=self.work/f'{i}.ydk'
            path.write_text(''.join(tag+'\n'+''.join(str(x)+'\n' for x in cards) for tag,cards in zip(('#main','#extra','!side'),z)))
            route=path.with_suffix('.routes')
            route.unlink(missing_ok=True)
            if mode=='new' and i==0:shutil.copy2(Q/'models'/(profiles[k]+'.routes'),route)
        ready=self.host/f'ready-{port}.txt'
        ready.unlink(missing_ok=True)
        self.replay.unlink(missing_ok=True)
        (self.host/'result.tmp').unlink(missing_ok=True)
        for log in self.host.glob('*.log'):log.write_bytes(b'')
        host=sp.Popen([str(self.host/'RouteArena.exe')],cwd=self.host,stdout=sp.DEVNULL,stderr=sp.DEVNULL,creationflags=flags,env=dict(os.environ,STUDIO_QA_PORT=str(port),STUDIO_QA_SEED=str(seed)))
        try:
            deadline=time.monotonic()+12
            while not ready.exists() or not ready.stat().st_size:
                if host.poll()!=None or time.monotonic()>deadline:raise RuntimeError('host failed')
                time.sleep(.005)
            logs=[[],[]]
            for j,i in enumerate((first,1-first)):
                self.bots[i].go(['Deck='+('Lucky' if i==0 else names[ids[i]]),'Name=SIM '+'AB'[i]+' G1','Host=127.0.0.1','Version='+ready.read_text(),f'Port={port}',f'Seed={seed+i}',f'Hand={j+1}','Debug=false','Chat=false',f'Explore={int(mode=="train")}','DeckFile='+str(self.work/f'{i}.ydk')])
                logs[i]=self.bots[i].until('QA_JOIN')
            deadline=time.monotonic()+int(os.environ.get('NPC_DUEL_TIMEOUT','65'))
            while not self.replay.exists():
                if any('LAB_READY' in list(b.queue.queue)[-2:] for b in self.bots):raise RuntimeError('premature exit '+str([list(b.queue.queue)[-14:] for b in self.bots]))
                if time.monotonic()>deadline:raise RuntimeError(('replay timeout',[list(b.queue.queue)[-5:] for b in self.bots]))
                time.sleep(.007)
            for i,b in enumerate(self.bots):
                deadline=time.monotonic()+3
                while not any(x and x.startswith('QA_END ') for x in logs[i]):
                    if time.monotonic()>deadline:raise RuntimeError(('end',logs[i][-6:]))
                    logs[i].append(b.queue.get(timeout=3))
        finally:
            if host.poll()==None:host.terminate()
            host.wait()
        for i,b in enumerate(self.bots):
            logs[i]+=b.until('LAB_READY')
            lines=logs[i]
            assert (any(x.startswith('PROFILE ') for x in lines) if i==0 else 'PROFILE '+profiles[ids[i]] in lines),lines[:12]
            assert 'QA_LOAD '+'|'.join(','.join(map(str,z)) for z in zs[i]) in lines,lines[:12]
            assert any(re.match('ROUTES [1-9]',x) for x in lines)==(mode=='new' and not i),lines[:12]
            assert not any(re.search('Exception|script error|failed to load|Tick Error',x,re.I) for x in lines),lines[-12:]
        assert not any(p.stat().st_size for p in self.host.glob('*.log'))
        blob=self.replay.read_bytes()
        verify_replay(blob)
        seats=replay_decks(blob)
        for j,i in enumerate((first,1-first)):
            assert seats[j]==(f'SIM {"AB"[i]} G1',sorted(zs[i][0]),sorted(zs[i][1])),seats
        flag,_,body=study.content(blob)
        cur=study.Cursor(body)
        for _ in range(2):cur.pop(40*cur.int(4))
        cur.pop(8 if flag&256 else 4)
        hands=[[],[]];turn=0;winner=None;digest=hashlib.sha256()
        moves=[[],[]];stack=[]
        for op,p in study.replay_packets(cur):
            assert op!=1
            if op==71:stack.append(p[0])
            if op==73:assert stack.pop()==p[0]
            if op==74:assert not stack
            if op==5:winner=p[0]
            if op==40:turn+=1
            if op==90 and turn==0:hands[first^p[0]]=[int.from_bytes(p[j:j+4],'little') for j in range(5,len(p),8)]
            if turn in (1,2) and op in (50,60,61,62,63,70,75,76):moves[(turn-1)^first].append([op,p.hex()])
            if op in (5,40,41,50,60,61,62,63,70,71,72,73,74,90):digest.update(bytes([op])+p)
        assert winner in (0,1,2) and hands==[z[0][:5] for z in zs],hands
        stats=[]
        for i,lines in enumerate(logs):
            exp=2 if winner==2 else int(winner!=(i^first))
            assert f'QA_END {exp} {turn}' in lines,lines[-8:]
            stats.append(dict(reward=[1,-1,0][exp],lines=[l for l in lines if l.startswith(('RT ','RS ','RE ','FIELD '))],events=moves[i]))
        if save:save.write_bytes(blob)
        return dict(hands=hands,turns=turn,trace=digest.hexdigest(),win=int(winner==first),draw=int(winner==2),choices=[x for x in logs[0] if x.startswith('CHOICE ')],moves=moves[0])
    def close(self):
        self.reset();self.tmp.cleanup()
local=threading.local()
arenas=[]
