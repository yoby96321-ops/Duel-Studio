"""Turn-level episodic training. Never learn from evaluation duels."""
from collections import Counter
ASH={'14558127','14558128'}
def turns(lines):
    trace=None
    for line in lines:
        parts=line.split()
        if not parts:continue
        if parts[0]=='RT':
            trace=dict(turn=int(parts[1]),steps=[])
        elif trace is not None and parts[0]=='RS':
            _,key,state,match,options=parts
            trace['steps'].append((key,state,int(match),options.split(',')))
        elif trace is not None and parts[0]=='RE':
            trace['monsters'],trace['hand'],trace['extra']=map(int,parts[1:])
            yield trace
            trace=None

def is_ash(key):
    return key.startswith('B') and key.split(':')[-1] in ASH

def fit(rows):
    """Monte Carlo return for each decision in a completed own turn.
    Only summons strictly after the decision contribute a summon bonus.
    Store full routes, including failures to avoid positive-only bias.
    """
    routes=[]
    stats=Counter()
    for row in rows:
        for turn in turns(row.get('lines',())):
            steps=turn['steps']
            if not steps or len(steps)>256:continue
            score=24*row['reward']+min(turn['monsters'],3)*4+min(turn['hand'],5)*2+min(turn['extra'],2)*12
            suffix=[]
            extra=0
            interrupted=False
            ash_recovery=False
            for key,state,_,options in reversed(steps):
                if key.startswith('X'):extra+=1
                if key.startswith('B') and extra:interrupted=True
                v=score+int(extra>0)*36+int(extra>1)*8
                suffix.append(f'{key}|{state}|{v}')
                if key.startswith(('C511:','C512:','C513:','C533:')):stats['material']+=1
                if is_ash(key):
                    stats['ash']+=1
                    ash_recovery |= extra>0
            stats['ash_recoveries']+=int(ash_recovery)
            stats['recoveries']+=int(interrupted)
            stats['turns']+=1
            stats['extra_turns']+=int(extra>0)
            routes.append('R1\t'+'\t'.join(reversed(suffix))+'\n')
    return ''.join(routes),dict(stats)
