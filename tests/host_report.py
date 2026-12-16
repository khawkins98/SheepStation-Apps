"""Compare a SheepDisk report for a fresh default suite with its build inputs."""
from pathlib import Path
import argparse
import struct
import re


def expected(root, cues):
    audio = {name: ('File', (root/'out/Cues'/name).stat().st_size, 0)
             for name in ('Bell.wav','Crossfade.wav','Curtain.wav')}
    if cues:
        return audio
    vault = sum((root/'build/Vault'/name).stat().st_size
                for name in ('Monitor 1.shp','Monitor 2.shp'))
    rows = {'Cues': ('Folder',sum(item[1] for item in audio.values()),0),
            'Vault': ('Folder',vault,0)}
    for binary in (root/'out/suite').glob('*.bin'):
        with binary.open('rb') as f:
            data, resource = struct.unpack_from('>II', f.read(128), 83)
        player = binary.stem == 'CueSheet'
        rows['Player' if player else binary.stem] = (
            'Folder' if player else 'File',data,resource)
    if len(rows)!=16 or 'Player' not in rows:
        raise ValueError('Expected the default 14-application build')
    return rows


def check(report, rows):
    with report.open('rb') as f:
        raw = f.read(100001)
    if len(raw)>100000:
        raise ValueError('Report over protocol bound')
    lines = raw.decode('ascii').split('\n')
    header = ['SheepDisk / guest-reported logical bytes',f'Rows: {len(rows)}',
              f'Data: {sum(item[1] for item in rows.values())}',
              f'Resource: {sum(item[2] for item in rows.values())}', '',
              'Kind    Data  Resource  Name (escaped MacRoman)']
    if lines[:6]!=header or lines[-1]!='' or len(lines)!=len(rows)+7:
        raise ValueError('Unexpected totals, row count or header')
    remaining = rows.copy()
    for line in lines[6:-1]:
        match = re.fullmatch(r'(File    |Folder  )([0-9]+)  ([0-9]+)  (.+)',line)
        if not match:
            raise ValueError('Malformed row')
        kind, data, resource, name = match.groups()
        if remaining.pop(name,None)!=(kind.strip(),int(data),int(resource)):
            raise ValueError('Unknown, duplicate or mismatched row')
    print(report, *header[1:4])


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build_root',type=Path)
    parser.add_argument('report',type=Path)
    parser.add_argument('--cues',action='store_true')
    args=parser.parse_args()
    check(args.report,expected(args.build_root,args.cues))
