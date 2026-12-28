import tempfile, shutil, sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from verify import verify
from catalog import inventory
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


def check_slack(image):
    # Find the empty and populated Player entries by name, type, flags and
    # child count, independently of the date scanner. Skip the directory ID.
    prefix = b'\x06Player\0\x01\0\0\0\0'
    stale = image.index(prefix + b'\0') + len(prefix) + 1 + 4
    live = image.index(prefix + b'\x01') + len(prefix) + 1 + 4
    changed = bytearray(image)
    changed[stale] ^= 1
    try:
        compare_disc(image, changed)
    except ValueError as exc:
        if str(exc) != 'HFS date field layout changed':
            raise
    else:
        raise RuntimeError('Accepted a stale date inconsistent with its directory')
    changed[stale+4] ^= 1
    changed[live] ^= 1
    if compare_disc(image, changed) != {'directory': 1, 'empty directory copy': 2}:
        raise RuntimeError('Expected matching Player creation dates')

    # A partial Cues entry at an odd address in the slack used to mask
    # unrelated changes if its dates tracked the live Cues creation time.
    cues = image.index(b'\x04Cues\0\x01\0\0\0\0\x03') - 4
    fake = stale + 35
    pair = [bytearray(image), bytearray(image)]
    pair[1][cues+20] ^= 1
    for disk in pair:
        disk[fake:fake+28] = (disk[cues:cues+14] + bytes(2)
                              + disk[cues+16:cues+20] + disk[cues+20:cues+24]*2)
    try:
        compare_disc(*pair)
    except ValueError as exc:
        if str(exc) != f'CueSheet.dsk difference outside HFS dates at byte {fake+20}':
            raise
    else:
        raise RuntimeError('Accepted fabricated Cues dates in catalog slack')
    print('Verified the Player copy and rejected fabricated catalog dates')


image = Path('out/CueSheet.dsk').read_bytes()
check_dates(image)
check_slack(image)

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
