"""Generate or check a stereo stream with an aperiodic signal across all joins."""
import argparse
import hashlib
from pathlib import Path
import struct
import wave

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('wavefile',type=Path)
parser.add_argument('--capture',type=Path)
parser.add_argument('--offset',type=int,default=0)
parser.add_argument('--stopped',action='store_true')
args=parser.parse_args()
rate=44100
frames=rate*18+117
if args.capture is None:
    with args.wavefile.open('xb') as raw, wave.open(raw,'wb') as wav:
        wav.setparams((2,2,rate,frames,'NONE','not compressed'))
        pcm=bytearray()
        # Two independent triangle waves with long joint period, including the tail.
        for n in range(frames):
            a=abs(n*397%65521-32760)//4-4095
            b=abs(n*593%65519-32759)//4-4095
            pcm.extend(struct.pack('<hh',a,b))
        wav.writeframes(pcm)
    print(args.wavefile,frames,'stereo frames',len(pcm),'PCM bytes')
else:
    with wave.open(str(args.wavefile),'rb') as wav:
        if wav.getparams()[:4]!=(2,2,rate,frames):
            raise SystemExit('Wrong test clip format')
        expected=wav.readframes(frames)
    with args.capture.open('rb') as capture:
        capture.seek(args.offset)
        data=capture.read(len(expected)+rate*4*8)
    intro=expected[:rate]
    start=data.find(intro)
    if start<0 or (args.offset+start)%4:
        raise SystemExit('No aligned first quarter-second')
    if data.find(intro,start+len(intro))>=0:
        raise SystemExit('Second onset in recording')
    part=data[start:start+len(expected)]
    if args.stopped:
        cut=part.find(bytes(rate*4//10))
        if cut<rate or cut%4:
            raise SystemExit('No aligned stop followed by 100 ms of silence')
        part=part[:cut]
        expected=expected[:cut]
    if part!=expected:
        first=next((i for i,(a,b) in enumerate(zip(part,expected)) if a!=b),len(part))
        raise SystemExit(f'First difference at frame {first//4} after onset at byte {start+args.offset}')
    print('Exact frames',len(part)//4,'onset byte',start+args.offset,'sha256',hashlib.sha256(part).hexdigest())
