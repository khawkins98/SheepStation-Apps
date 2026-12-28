import tempfile, shutil, sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from verify import verify
from catalog import date_fields, inventory
from disc_dates import compare_disc
from volume_icons import root_flags_offset


def check_dates(image):
    # Locate the player independently of the comparison's date table.
    volume = 64 * 512
    meta, _ = inventory(image[volume:])['Rehearsal:Player:CueSheet']
    record = image.index(meta, volume)
    root = volume + root_flags_offset(image[volume:]) - 30
    player = image.index(b'Joy!peffpwpc', volume)
    copy = bytearray(image)
    for pos in (volume+1024+2, len(image)-1024+9, root+10, root+17, record+44, record+51):
        copy[pos] ^= 1
    if compare_disc(image, copy) != {'volume': 2, 'directory': 2, 'file': 2}:
        raise RuntimeError('Expected only volume, root and player date changes')

    # Keep the date changes in place while adding one unrelated difference.
    for pos in (2048, volume+1024+10, root+18, record+12, record+52, player, len(image)-1):
        copy[pos] ^= 1
        try:
            compare_disc(image, copy)
        except ValueError as exc:
            if str(exc) != f'CueSheet.dsk difference outside HFS dates at byte {pos}':
                raise
        else:
            raise RuntimeError(f'Accepted non-date difference at byte {pos}')
        copy[pos] ^= 1
    print('Rejected partition, volume, Finder, backup date, fork and trailing changes')
    for offset, kind in date_fields(image[volume:]).items():
        if kind != 'empty directory copy':
            continue
        # A stale timestamp may vary between builds but must still match its source.
        bad = bytearray(image)
        bad[volume+offset] ^= 1
        try:
            compare_disc(image, bad)
        except ValueError as exc:
            if str(exc) != 'HFS date field layout changed':
                raise
        else:
            raise RuntimeError('Accepted unrelated bytes in catalog slack')
        print('Rejected a stale date inconsistent with its directory')


check_dates(Path('out/CueSheet.dsk').read_bytes())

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
