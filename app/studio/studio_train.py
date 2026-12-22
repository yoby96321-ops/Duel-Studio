"""WindBot main phase policy. Only scored, complete local duels contribute."""
import base64,collections,concurrent.futures,hashlib,json,os,re,shutil,socket,sqlite3,subprocess,tempfile,time,uuid,msvcrt
from pathlib import Path
from contextlib import contextmanager
import studio_routes
HERE=Path(__file__).resolve().parent
G=HERE.parent
DATA=G.parent/'使用者資料/Trainer'
BOT=G/'WindBot/Learner'
HOST=G/'studio/TrainingHost'
OUT=G/'WindBot'
def read(p,default):
    if not p.exists():return default
    return json.loads(p.read_text(encoding='utf-8-sig'))
def write(p,t):
    p.parent.mkdir(exist_ok=True,parents=True)
    q=p.with_name(uuid.uuid4().hex+'.tmp')
    q.write_text(t,encoding='utf8')
    os.replace(q,p)
def dump(p,v):write(p,json.dumps(v,ensure_ascii=False,indent=1))
@contextmanager
def exclusive(key):
    DATA.mkdir(exist_ok=True,parents=True)
    with (DATA/(key+'.lock')).open('a+b') as f:
        if not f.tell():f.write(b'0');f.flush()
        f.seek(0)
        try:msvcrt.locking(f.fileno(),msvcrt.LK_NBLCK,1)
        except OSError:raise ValueError('已有相同訓練在執行，請稍後再試。')
        yield
def databases():
    delta=G/'repositories/delta-bagooska'
    return [G/'expansions/cards.cdb',delta/'cards.delta.cdb',*delta.glob('release-*.cdb'),*delta.glob('prerelease-*.cdb')]
def check(t):
    parts=re.split(r'(?m)^(?:#main|#extra|!side)\s*$',t)
    if len(parts)!=4:raise ValueError('牌表分區不完整')
    zones=[[int(s) for s in z.splitlines() if s.strip() and not s.startswith('#')] for z in parts[1:]]
    if not 40<=len(zones[0])<=60 or max(map(len,zones[1:]))>15:raise ValueError('牌表張數不符')
    pool={}
    for p in databases():
        if p.exists():
            with sqlite3.connect(p.as_uri()+'?mode=ro',uri=True) as db:pool.update(db.execute('select id,type from datas'))
    for i,z in enumerate(zones):
        for c in z:
            if c not in pool:raise ValueError('卡庫找不到卡號 '+str(c))
            if i<2 and bool(pool[c] & 0x4802040)!=bool(i):raise ValueError('主牌或額外分區錯誤 '+str(c))
    return zones
def duel(deck,enemy,i,work,explore,stop):
    # The fixed-order QA host lets the trainer control both shuffled lists,
    # the side to move and the presence of an interruption. No test seeds here.
    import random
    stress=explore and i%4>=2
    seed=random.SystemRandom().randrange(10000000,1000000000)
    rng=random.Random(seed)
    def prepare(src,side):
        z=check(src.read_text(encoding='utf-8-sig'))
        rng.shuffle(z[0])
        if side and stress:
            if 14558127 in z[0]:z[0].remove(14558127)
            else:z[0].pop()
            z[0].insert(0,14558127)
        p=work/f'{i}-{side}.ydk'
        write(p,''.join(tag+'\n'+''.join(str(c)+'\n' for c in cards) for tag,cards in zip(('#main','#extra','!side'),z)))
        if side==0 and not explore:
            for suffix in ('.policy','.routes'):shutil.copy2(src.with_suffix(suffix),p.with_suffix(suffix))
        return p
    deck=prepare(deck,0)
    opponent=prepare(OUT/'Decks'/('AI_'+enemy+'.ydk'),1)
    for port in random.sample(range(31000,39990),80):
        with socket.socket() as sk:
            try:sk.bind(('127.0.0.1',port));break
            except OSError:continue
    else:raise RuntimeError('無可用的本機連接埠')
    host=work/str(i)
    shutil.copytree(HOST,host)
    dbs=databases()
    for p in dbs:shutil.copy2(p,host/'expansions'/p.name)
    db=base64.b64encode(json.dumps(list(map(str,dbs))).encode()).decode()
    logs=[work/(str(i)+'-'+str(j)+'.log') for j in range(3)]
    procs=[]
    def launch(exe,args,player=None):
        with logs[len(procs)].open('wb') as f:
            procs.append(subprocess.Popen([str(exe),*args],cwd=exe.parent,env=dict(os.environ,STUDIO_QA_PORT=str(port),STUDIO_QA_SEED=str(seed),STUDIO_BOT_SEED=str(seed+(player or 0)),STUDIO_ROUTE_LOG='1',STUDIO_EXPLORE=str(int(explore and player==0))),creationflags=subprocess.CREATE_NO_WINDOW,stdout=f,stderr=subprocess.STDOUT))
    try:
        launch(host/'RouteArena.exe',[])
        ready=host/f'ready-{port}.txt'
        for _ in range(200):
            if procs[0].poll()!=None:raise RuntimeError('核心初始化失敗 '+str(procs[0].returncode))
            if ready.exists() and ready.stat().st_size:break
            if stop.is_set():return {}
            time.sleep(.05)
        else:raise RuntimeError('對戰核心啟動失敗')
        for j,side in enumerate([i%2,1-i%2]):
            name='Lucky' if side==0 or stress else enemy
            args=['Deck='+name,'Name=SIM '+('AB'[side])+' G1','Host=127.0.0.1','Port='+str(port),'Version='+ready.read_text(),'Hand='+str(1+j),'DbPaths='+db,'AssetPath=.','Debug=false','Chat=false']
            args.append('DeckFile='+str(deck if side==0 else opponent))
            launch(BOT/'WindBot.exe',args,side)
            time.sleep(.16)
        for _ in range(550):
            if stop.is_set() or all(b'QA_END ' in p.read_bytes() for p in logs[1:]) or any(p.poll()!=None for p in procs):break
            time.sleep(.1)
    finally:
        for p in procs:
            if p.poll()==None:p.terminate()
            p.wait()
    a,b=[p.read_text(encoding='utf8',errors='replace') for p in (logs[1+i%2],logs[2-i%2])]
    x,y=[re.search(r'QA_END (\d) (\d+)',t) for t in (a,b)]
    expected='|'.join(','.join(re.findall(r'(?m)^\d+$',z)) for z in re.split('#extra|!side',deck.read_text(encoding='utf8')))
    if (not x or not y or x[2]!=y[2] or (x[1]+y[1]) not in ('01','10','22') or 'QA_LOAD '+expected+'\n' not in a
        or re.search('Exception|Script Error|failed to load',a+b,re.I) or any(p.stat().st_size for p in host.glob('*.log'))
        or not re.search('QA_ACT |QA_FIELD ',a) or (not explore and (not re.search(r'POLICY [1-9]',a) or not re.search(r'ROUTES [1-9]',a)))):return {}
    return dict(enemy=enemy,seed=seed,first=i%2==0,stress=stress,lines=[s for s in a.splitlines() if s.startswith(('RS ','RT ','RE '))],turns=int(x[2]),win=x[1]=='0',reward={'0':1,'1':-1,'2':0}[x[1]],actions=re.findall(r'CHOICE ([OR][01][APN]\d+)',a))
def fit(rows):
    stats=collections.defaultdict(list)
    for r in rows:
        for key in set(r['actions'])|{c[2:] for c in r['actions']}:stats[key].append(r['reward'])
    return ''.join(f'{k} {round(1000*sum(v)/(len(v)+4))}\n' for k,v in sorted(stats.items()))
def train(text,update,stop,n=48):
    zones=check(text)
    body=''.join(tag+'\n'+''.join(str(c)+'\n' for c in z) for tag,z in zip(('#main','#extra','!side'),zones))
    key=hashlib.sha256(body.encode()).hexdigest()[:16]
    name=re.sub(r'[^\w\u3400-\u9fff\- ]','',text.splitlines()[0].lstrip('#')).strip()[:10] or '新牌組'
    label=name+'·'+key[:4]
    with exclusive(key):
        work=DATA
        work.mkdir(parents=True,exist_ok=True)
        with tempfile.TemporaryDirectory(dir=work) as w:
            # Arena resolves ../../../../執行環境 relative to its working directory.
            w=Path(w)
            deck=w/(key+'.ydk')
            write(deck,body)
            history=DATA/(key+'.json')
            rows=read(history,[])
            games=[]
            enemies=['Evilswarm','Blackwing','Gravekeeper','Lightsworn']
            with concurrent.futures.ThreadPoolExecutor(3) as pool:
                batch=[pool.submit(duel,deck,enemies[(i//4)%4],i,w,True,stop) for i in range(n)]
                for i,f in enumerate(concurrent.futures.as_completed(batch),1):
                    r=f.result()
                    if r:games.append(r)
                    update(i,n+1,f'探索動點、素材及受阻後的路線　{i} / {n}　有效對局 {len(games)}')
                    if stop.is_set():
                        for future in batch:future.cancel()
                        return '已停止，未更動現有機器人。'
            if len(games)<max(3,n//2):raise ValueError('有效對局不足，請先檢查卡庫與腳本。未發布機器人。')
            rows=(rows+games)[-500:]
            model=fit(rows)
            routes,stats=studio_routes.fit(rows)
            if not routes:raise ValueError('未取得有效的展開路線，保留原有策略。')
            write(deck.with_suffix('.routes'),routes)
            if not model:raise ValueError('尚無可學習的主要階段操作。')
            write(deck.with_suffix('.policy'),model)
            update(n,n+1,'載入新策略，進行驗收對戰…')
            test=duel(deck,'Evilswarm',n,w,False,stop)
            if stop.is_set():return '已停止，未更動現有機器人。'
            if not test:raise ValueError('驗收對戰未完成，保留原有機器人。')
            with exclusive('registry'):
                idx=OUT/'trained.json'
                prior=read(idx,[])
                target=OUT/'Learned'/deck.name
                write(target,body)
                write(target.with_suffix('.policy'),model)
                write(target.with_suffix('.routes'),routes)
                dump(history,rows)
                dump(DATA/(key+'-test.json'),test)
                dump(idx,[dict(key=key,label=label)]+[r for r in prior if r['key']!=key])
            update(n+1,n+1,'已通過驗收對戰')
            return f'已建立「自訓｜{label}」\n累計 {len(rows)} 局，記錄 {stats.get("turns",0)} 個回合，含 {stats.get("material",0)} 次素材選擇。\n灰流麗無效 {stats.get("ash",0)} 次，之後仍出額外 {stats.get("ash_recoveries",0)} 回合。\n請新建電腦對戰房間，在機器人清單選取。'
