import base64, csv, hashlib, json, os, random, re, shutil, socket, subprocess, sys, tempfile, time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
ROOT=Path(sys.argv[-1]).resolve()
OUT=ROOT/'使用者資料/RouteAB'
sys.path.insert(0,str(ROOT/'執行環境/studio'))
import studio_train as tr
import study
from event_decks import replay_decks
from tournament_analysis import verify_replay
KEY='fd9028840fe13b26'
LEARNED=tr.OUT/'Learned'/f'{KEY}.ydk'
BOT=OUT/'learner/test/WindBot.exe'
HOST=ROOT/'原始碼與開發/EDOProNativeBuild/TacticsQA/bin/release/ab_duel.exe'
ENEMIES=('Evilswarm','Blackwing','Gravekeeper','Lightsworn')
ZONE=('#main','#extra','!side')
DBS=tr.databases()
DB=base64.b64encode(json.dumps(list(map(str,DBS))).encode()).decode()
def shuffled(zones,rng):
    main=zones[0].copy()
    rng.shuffle(main)
    return [main,*zones[1:]]
def do_duel(case,train,zones,port):
    idx,enemy,first,seed=case
    with tempfile.TemporaryDirectory(dir=OUT,prefix='run-') as temp:
        work=Path(temp)
        arena=work/'host'
        shutil.copytree(tr.HOST,arena)
        binary=arena/'AB.exe'
        shutil.copy2(HOST,binary)
        for db in DBS:shutil.copy2(db,arena/'expansions'/db.name)
        procs=[]
        def start(exe,cwd,args,seed_bot):
            with (work/f'{len(procs)}.log').open('wb') as log:
                procs.append(subprocess.Popen([str(exe),*args],cwd=cwd,stdout=log,stderr=subprocess.STDOUT,
                    creationflags=subprocess.CREATE_NO_WINDOW,env=dict(os.environ,STUDIO_QA_PORT=str(port),
                    STUDIO_QA_SEED=str(seed),STUDIO_BOT_SEED=str(seed_bot),STUDIO_EXPLORE='0')))
        try:
            start(binary,arena,[],seed)
            ready=arena/f'ready-{port}.txt'
            deadline=time.monotonic()+12
            while not ready.exists() or not ready.stat().st_size:
                if procs[0].poll() is not None or time.monotonic()>deadline:raise RuntimeError('arena start')
                time.sleep(.04)
            for j,i in enumerate((first,1-first)):
                deck=work/f'bot-{i}.ydk'
                deck.write_text(''.join(z+'\n'+''.join(f'{x}\n' for x in cards) for z,cards in zip(ZONE,zones[i])),encoding='utf8')
                if i==0 and train:shutil.copy2(LEARNED.with_suffix('.policy'),deck.with_suffix('.policy'))
                start(BOT,BOT.parent,['Deck='+('Lucky' if i==0 else enemy),f'Name=SIM {"AB"[i]} G1',f'Hand={j+1}',
                    'Host=127.0.0.1',f'Port={port}','Version='+ready.read_text(),'DbPaths='+DB,'AssetPath=.',
                    'Debug=false','Chat=false','DeckFile='+str(deck)],seed+i)
                time.sleep(.13)
            replay=arena/'result.yrpX'
            deadline=time.monotonic()+35
            while not replay.exists():
                if any(p.poll() is not None for p in procs) or time.monotonic()>deadline:raise RuntimeError('duel timeout')
                time.sleep(.045)
            time.sleep(.1)
        finally:
            for p in procs:
                if p.poll() is None:p.terminate()
                p.wait()
        logs=[(work/f'{j}.log').read_text(encoding='utf8',errors='replace') for j in (1,2)]
        for j,i in enumerate((first,1-first)):
            assert 'QA_LOAD '+'|'.join(','.join(map(str,z)) for z in zones[i])+'\n' in logs[j],logs[j][-500:]
            assert re.search(r'QA_END [012] \d+',logs[j]),logs[j][-450:]
            assert not re.search(r'Exception|script error|failed to load',logs[j],re.I),logs[j][-500:]
        assert not any(p.stat().st_size for p in arena.glob('*.log'))
        assert bool(re.search(r'POLICY [1-9]',logs[first]))==train
        blob=replay.read_bytes()
        verify_replay(blob)
        seats=replay_decks(blob)
        for j,i in enumerate((first,1-first)):
            assert seats[j]==(f'SIM {"AB"[i]} G1',sorted(zones[i][0]),sorted(zones[i][1]))
        flag,_,body=study.content(blob)
        cur=study.Cursor(body)
        for _ in range(2):cur.pop(40*cur.int(4))
        cur.pop(8 if flag&256 else 4)
        turns=0
        hands={}
        digest=hashlib.sha256()
        stack=[]
        terminal=None
        for op,p in study.replay_packets(cur):
            assert op!=1
            if op==71:stack.append(p[0])
            if op==73:assert stack and stack.pop()==p[0]
            if op==74:assert not stack
            if op==5:
                terminal=tuple(p)
            if op==40: turns+=1
            if not turns and op==90:
                hands[str(p[0]^first)]=[int.from_bytes(p[5+j*8:9+j*8],'little') for j in range(int.from_bytes(p[1:5],'little'))]
            if op in (5,40,41,50,60,62,70,71,72,73,74,90):
                digest.update(bytes([op])+len(p).to_bytes(4,'little')+p)
        assert hands=={str(i):zones[i][0][:5] for i in range(2)},hands
        moves=re.findall(r'CHOICE ([OR][01][APN]\d+)',logs[first])
        assert terminal is not None
        winner,reason=terminal
        for seat,log in enumerate(logs):
            result=re.search(r'QA_END ([012]) (\d+)',log)
            assert int(result[1])==(2 if winner==2 else int(seat!=winner))
            assert int(result[2])==turns
        return dict(win=int(winner==first),draw=int(winner==2),turns=turns,hands=hands,
                    choices=moves,trace=digest.hexdigest(),reason=reason,terminal_chain=stack)
