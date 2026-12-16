"""Generate three original stereo rehearsal cues in a fresh Cues folder."""
import wave, math, struct
from pathlib import Path
import sys
out=Path(sys.argv[1])
out.mkdir()
rate=44100
beat=0.5 if "--short" in sys.argv else 2
for name,tones in [('Bell',[523,784,1047,784]),('Crossfade',[220,277,330,415]),('Curtain',[659,587,494,392])]:
    b=bytearray()
    for i in range(int(4*beat*rate)):
        t=i/rate
        q=int(t/beat)
        dt=t-beat*q
        w=2*math.pi*tones[q]*dt
        env=min(1.,dt*90)*math.exp(-1.6*dt)*min(1.,(beat-dt)*12)
        a=int((math.sin(w)+.2*math.sin(2.012*w))*env*12500)
        b.extend(struct.pack('<hh',a,a))
    with wave.open(str(out/(name+'.wav')),'wb') as f:
        f.setparams((2,2,rate,0,'NONE','not compressed'))
        f.writeframes(b)
