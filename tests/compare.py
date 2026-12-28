"""Compare verified outputs. HFS creation and modification dates can vary."""
from pathlib import Path
import json
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from verify import verify, CLIPS
from disc_dates import compare_disc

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
x,y=[(path/'CueSheet.bin').read_bytes() for path in paths]
if len(x)!=len(y):
    raise SystemExit('CueSheet.bin size changed')
diffs=[i for i,(l,r) in enumerate(zip(x,y)) if l!=r]
if any(i not in (*range(91,99),124,125) for i in diffs):
    raise SystemExit('MacBinary difference outside dates and checksum')
print('CueSheet.bin date and CRC differences at zero-based offsets',diffs)
counts=compare_disc(*[(path/'CueSheet.dsk').read_bytes() for path in paths])
print('CueSheet.dsk changed HFS date bytes by record type',dict(counts))
print('Matched source, toolchain, forks, Finder metadata and sample hashes')
