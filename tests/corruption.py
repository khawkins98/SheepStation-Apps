import tempfile, shutil, sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from verify import verify

with tempfile.TemporaryDirectory() as t:
    stage=Path(t)/'fixture'
    shutil.copytree('out',stage)
    pin=verify(stage)
    try:
        verify(stage, '')
    except ValueError as exc:
        if str(exc) != 'manifest pin mismatch':
            raise
    else:
        raise RuntimeError('Empty manifest pin accepted')
    with (stage/'CueSheet.dsk').open('r+b') as f:
        f.seek(2048)
        old=f.read(1)[0]
        f.seek(2048)
        f.write(bytes([old^1]))
    try:
        verify(stage,pin)
    except ValueError as exc:
        if str(exc)!='checksum mismatch for CueSheet.dsk':
            raise
        print('Rejected changed image')
    else:
        raise RuntimeError('corruption went undetected')
