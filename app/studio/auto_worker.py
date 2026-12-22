"""Independent queue so closing the match picker never interrupts replay generation."""
import concurrent.futures
import re
import subprocess
import sys
import time
import auto_series as series
import studio_train as tr
import studio_events as ev


def launch(video=None,refresh=False):
    args=[sys.executable,'-B',str(tr.HERE/'auto_worker.py')]
    if video:
        ev.url(video)
        args.append(video)
    elif refresh:
        args.append('--refresh')
    subprocess.Popen(args,cwd=tr.HERE,creationflags=subprocess.CREATE_NO_WINDOW,
                     stdin=subprocess.DEVNULL,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)


def run(refresh):
    if refresh:
        try:
            ev.search()
        except Exception as err:
            tr.write(series.STORE/'last-search-error.txt',type(err).__name__)
    pending=[]
    for item in ev.library():
        v=series.key(item['video'])
        if v==ev.VID or v in pending:
            continue
        row=series.status(v)
        if series.complete(row):
            continue
        if row.get('stage')=='待補資料' and time.time()-row.get('updated',0)<21600:
            continue
        pending.append(v)
    with concurrent.futures.ThreadPoolExecutor(2) as pool:
        list(pool.map(series.process,pending))


if __name__=='__main__':
    try:
        if len(sys.argv)==2 and re.fullmatch('[a-zA-Z0-9_-]{11}',sys.argv[1]):
            series.process(series.key(sys.argv[1]))
        else:
            with tr.exclusive('auto-series-queue'):
                run('--refresh' in sys.argv)
    except ValueError:
        pass
