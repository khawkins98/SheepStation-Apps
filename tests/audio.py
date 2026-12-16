"""Find a continuous exact stereo clip or truncated prefix in a bounded capture."""
from pathlib import Path
import argparse, wave, hashlib
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('capture',type=Path)
p.add_argument('clip',choices=['Bell','Crossfade','Curtain'])
p.add_argument('--offset',type=int,default=0,help='byte count read just before Go')
p.add_argument('--seconds',type=int,default=14)
p.add_argument('--stopped',action='store_true',help='expect prefix followed by at least 100 ms of silence')
a=p.parse_args()
rate=44100
with wave.open(str(Path(__file__).resolve().parents[1]/'out'/'Cues'/(a.clip+'.wav'))) as w:
    assert w.getparams()[:4]==(2,2,rate,8*rate)
    expected=w.readframes(w.getnframes())
with a.capture.open('rb') as f:
    f.seek(a.offset)
    data=f.read(a.seconds*4*rate)
intro=expected[:rate]
start=data.find(intro)
if start < 0 or (a.offset+start)%4:
    raise SystemExit('No aligned match to first quarter-second')
if data.find(intro,start+len(intro))>=0:
    raise SystemExit('Additional onset detected in capture window')
part=data[start:start+len(expected)]
if a.stopped:
    silence=bytes(4*rate//10)
    cut=part.find(silence)
    if cut<rate or cut%4 or part[:cut]!=expected[:cut]:
        raise SystemExit('No exact prefix followed by aligned silence')
    part=part[:cut]
elif part!=expected:
    raise SystemExit('No complete stereo match')
print(a.clip, 'byte offset',a.offset+start, 'exact frames',len(part)//4,
      'seconds',round(len(part)/4/rate,4),'sha256',hashlib.sha256(part).hexdigest())
