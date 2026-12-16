"""Compare verified outputs. HFS creation and modification dates can vary."""
from pathlib import Path
import json
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from verify import verify, CLIPS

def read(path):
    print(path,verify(path))
    data=json.loads((path/'manifest.json').read_text())
    if data['dirty']:
        raise SystemExit('Use clean source checkouts')
    return data

if len(sys.argv)!=3:
    raise SystemExit('Usage: python3 tests/compare.py first/out second/out')
paths=list(map(Path,sys.argv[1:]))
a,b=map(read,paths)
for k in ('revision','compiler','application'):
    if a[k]!=b[k]:
        raise SystemExit('Mismatch in '+k)
for clip in CLIPS:
    if a['files']['Cues/'+clip]!=b['files']['Cues/'+clip]:
        raise SystemExit('Mismatch in '+clip)
for name in ('CueSheet.bin','CueSheet.dsk'):
    x,y=[(path/name).read_bytes() for path in paths]
    if len(x)!=len(y):
        raise SystemExit(name+' size changed')
    diffs=[i for i,(l,r) in enumerate(zip(x,y)) if l!=r]
    print(name,len(diffs),'different bytes, first offsets (zero-based)',diffs[:32])
    if name.endswith('.bin') and any(i not in (*range(91,99),124,125) for i in diffs):
        raise SystemExit('MacBinary difference outside dates and checksum')
print('Matched source, toolchain, forks, Finder metadata and sample hashes')
