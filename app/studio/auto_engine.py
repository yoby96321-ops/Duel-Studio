"""Generate a native replay with the local duel core and two isolated WindBot clients."""
import base64
import hashlib
import json
import os
import random
import re
import shutil
import socket
import subprocess
import tempfile
import time
from pathlib import Path

import studio_train as tr
import study
from tournament_analysis import verify_replay

STORE = tr.G.parent / '使用者資料' / 'AutoEvents'
OUTPUT = tr.HERE / 'Simulated'


def trace(blob):
    verify_replay(blob)
    flags, _, body = study.content(blob)
    c = study.Cursor(body)
    players = [c.pop(40*c.int(4)).decode('utf-16le').split('\0')[0] for _ in range(2)]
    c.pop(8 if flags & 256 else 4)
    links = chains = turns = 0
    stack = []
    actions = []
    for op, payload in study.replay_packets(c):
        if op == 1:
            raise ValueError('核心拒絕操作')
        if op == 40:
            turns += 1
        if op in (60, 62, 70):
            actions.append([payload[4], int.from_bytes(payload[:4], 'little')])
        if op == 71:
            stack.append(payload[0])
            links += 1
        if op == 73 and (not stack or stack.pop() != payload[0]):
            raise ValueError('連鎖順序不完整')
        if op == 74:
            if stack:
                raise ValueError('連鎖缺少結算')
            chains += 1
        if op == 5:
            winner, reason = payload
    if winner > 1 or not chains or stack or turns < 2 or not all(x.startswith('SIM ') for x in players):
        raise ValueError('未取得有效完賽紀錄')
    return dict(players=players, winner=winner, reason=reason, turns=turns, links=links,
                chains=chains, actions=actions, sha256=hashlib.sha256(blob).hexdigest())


def prepare(zones, hints, rng, deck):
    main, extra, side = zones
    pool = main.copy()
    rng.shuffle(pool)
    opening = []
    for card in dict.fromkeys(hints):
        if card in pool and len(opening) < 4:
            opening.append(card)
            pool.remove(card)
    text = ''.join(tag+'\n'+''.join(f'{c}\n' for c in zone)
                   for tag, zone in zip(('#main','#extra','!side'),(opening+pool,extra,side)))
    tr.write(deck, text)
    weights = [f'{key}{card} {1000-i}' for i,card in enumerate(dict.fromkeys(hints)) for key in 'ANP']
    tr.write(deck.with_suffix('.policy'), '\n'.join(weights))
    return '|'.join(','.join(map(str,z)) for z in (opening+pool, extra, side))


def play(video, game, attempt, decks, first, hints):
    rng = random.Random(f'{video}/{game}/{attempt}')
    with socket.socket() as sock:
        port = rng.randrange(31000,39990)
        sock.bind(('127.0.0.1', port))
    with tempfile.TemporaryDirectory(dir=STORE, prefix='run-') as tmp:
        work = Path(tmp)
        host = work/'host'
        shutil.copytree(tr.HOST,host)
        shutil.copy2(tr.HERE/'Simulated/autoplay.exe',host)
        dbs = tr.databases()
        for p in dbs:
            shutil.copy2(p,host/'expansions'/p.name)
        db = base64.b64encode(json.dumps(list(map(str,dbs))).encode()).decode()
        processes = []
        logs = []
        expected = []
        def start(exe, args):
            log = work/f'{len(processes)}.log'
            logs.append(log)
            with log.open('wb') as f:
                processes.append(subprocess.Popen([str(exe), *args],cwd=exe.parent,
                    env=dict(os.environ, STUDIO_QA_PORT=str(port), STUDIO_EXPLORE='0'),
                    creationflags=subprocess.CREATE_NO_WINDOW,stdout=f,stderr=subprocess.STDOUT))
        try:
            start(host/'autoplay.exe',[])
            ready = host/f'ready-{port}.txt'
            deadline = time.monotonic()+10
            while not ready.exists() or not ready.stat().st_size:
                if processes[0].poll() is not None or time.monotonic()>deadline:
                    raise RuntimeError('推演引擎啟動失敗')
                time.sleep(.04)
            for j, i in enumerate((first,1-first)):
                deck = work/f'{i}.ydk'
                expected.append(prepare(decks[i], hints[i], rng, deck))
                start(tr.BOT/'WindBot.exe', ['Deck=Lucky',f'Name=SIM {"AB"[i]} G{game}',
                    'Host=127.0.0.1',f'Port={port}','Version='+ready.read_text(),f'Hand={j+1}',
                    'DbPaths='+db,'AssetPath=.','Debug=false','Chat=false','DeckFile='+str(deck)])
                time.sleep(.25)
            result = host/'result.yrpX'
            deadline = time.monotonic()+45
            while not result.exists():
                if any(p.poll() is not None for p in processes) or time.monotonic()>deadline:
                    raise RuntimeError('牌組推演逾時或中斷')
                time.sleep(.08)
            time.sleep(.15)
        finally:
            for p in processes:
                if p.poll() is None:
                    p.terminate()
                p.wait()
        for p, cards in zip(logs[1:],expected):
            log = p.read_text(encoding='utf8',errors='replace')
            if 'QA_LOAD '+cards+'\n' not in log or re.search(r'Exception|script error|failed to load',log,re.I):
                raise ValueError('牌表或腳本載入失敗')
        if any(p.stat().st_size for p in host.glob('*.log')):
            raise ValueError('卡片腳本錯誤')
        blob = result.read_bytes()
        info = trace(blob)
        if info['players'][0]!=f'SIM {"AB"[first]} G{game}':
            raise ValueError('座位順序錯誤')
        info['first'] = first
        info['winner'] ^= first
        for action in info['actions']:
            action[0] ^= first
        return blob,info
