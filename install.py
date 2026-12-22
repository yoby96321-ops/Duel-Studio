"""Install the Windows release beside an existing EDOPro installation."""
from pathlib import Path
import argparse
import shutil
import sys

def copy_resources(base, target):
    for name in ('fonts','textures','sound','skin','script','lflists','expansions','repositories','notices','config/languages'):
        folder = base / name
        if folder.is_dir():
            print('Copying',name,flush=True)
            shutil.copytree(folder,target/name,ignore=shutil.ignore_patterns('.git','.github','*.bak','*.log','*.before-*'))
    for name in ('cacert.pem','ocgcore.dll','config/strings.conf','config/configs.json'):
        if (base/name).is_file():
            (target/name).parent.mkdir(parents=True,exist_ok=True)
            shutil.copy2(base/name,target/name)
    for item in base.glob('*.dll'):
        shutil.copy2(item,target/item.name)
    for name in ('deck','replay','screenshots','pics','puzzles','WindBot/Learned','studio/TrainingHost/replay','studio/TrainingHost/expansions'):
        (target/name).mkdir(parents=True,exist_ok=True)
    if (target/'config/languages/Chinese-Traditional-TW').is_dir():
        (target/'config/system.conf').write_text('language = Chinese-Traditional-TW\n',encoding='utf8')
    host=target/'studio/TrainingHost'
    for name in ('config/strings.conf','config/configs.json','ocgcore.dll','expansions/cards.cdb'):
        if (target/name).is_file():
            (host/name).parent.mkdir(parents=True,exist_ok=True)
            shutil.copy2(target/name,host/name)
    if (target/'lflists').is_dir():
        shutil.copytree(target/'lflists',host/'lflists',dirs_exist_ok=True)
    for name in ('WindBot','WindBot/Learner','WindBot/Runtime2026'):
        if (base/'WindBot/Dialogs').is_dir():
            shutil.copytree(base/'WindBot/Dialogs',target/name/'Dialogs',dirs_exist_ok=True)
        for lib in ('sqlite3.dll','Mono.Data.Sqlite.dll'):
            if (base/'WindBot'/lib).is_file():
                shutil.copy2(base/'WindBot'/lib,target/name/lib)
    if (base/'pics').is_dir():
        print('Optional: copy your card images to',target/'pics')

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('edopro',nargs='?',type=Path)
    parser.add_argument('--output',type=Path,default=Path.home()/'DuelStudio')
    args=parser.parse_args()
    base=(args.edopro or Path(input('EDOPro folder: ').strip().strip('"'))).resolve()
    output=args.output.resolve()
    source=Path(__file__).resolve().parent/'app'
    if not (source/'Duel-Studio.exe').is_file():
        sys.exit('Download the Windows ZIP under Releases.')
    for name in ('textures','fonts','script','config/strings.conf','ocgcore.dll','WindBot/Mono.Data.Sqlite.dll','WindBot/sqlite3.dll','WindBot/Dialogs'):
        if not (base/name).exists():
            sys.exit('Missing EDOPro resource: '+name)
    if output.exists() or base in output.parents or source in output.parents:
        sys.exit('Choose a new folder outside the supplied installation with --output.')
    target=output/'app'
    shutil.copytree(source,target)
    copy_resources(base,target)
    (output/'Start.cmd').write_text('@echo off\ncd /d "%~dp0app"\nstart "" "Duel-Studio.exe"\n',encoding='ascii')
    print('Installed:',output/'Start.cmd')
if __name__=='__main__':
    main()

