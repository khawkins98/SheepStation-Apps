"""Companion test disc for an isolated guest. It never goes into the release."""
from pathlib import Path
import tempfile, os, subprocess
root=Path(__file__).resolve().parents[1]
disk=root/'build/CueTests.dsk'
with tempfile.TemporaryDirectory() as work:
    def h(*cmd):
        subprocess.run(cmd,check=True,env=dict(os.environ,HOME=work))
    import sys
    subprocess.run([sys.executable,root/'tests/stream-sample.py',Path(work)/'Long.wav'],check=True)
    with disk.open('wb') as f:
        f.truncate(12*1024*1024)
    h('hformat','-l','Cue Tests',disk)
    try:
        h('hcopy','-m',root/'build/CueTest.bin',':CueTest')
        h('hmkdir',':Rehearsal')
        h('hmkdir',':Rehearsal:Player')
        h('hmkdir',':Rehearsal:Cues')
        h('hcopy','-m',root/'out/CueSheet.bin',':Rehearsal:Player:CueSheet')
        for clip in ['Bell.wav','Crossfade.wav','Curtain.wav','Long.wav']:
            src=Path(work)/clip if clip=='Long.wav' else root/'out/Cues'/clip
            dest=':Rehearsal:Cues:'+clip
            h('hcopy','-r',src,dest)
            h('hattrib','-t','WAVE','-c','TVOD',dest)
        longshow=Path(work)/'Long show'
        longshow.write_bytes(b'::Cues:Long.wav\tStream across all buffer boundaries\r')
        h('hcopy','-r',longshow,':Long show')
        h('hattrib','-t','CuLs','-c','CuSh',':Long show')
        missing=Path(work)/'Missing'
        missing.write_bytes(b'::Cues:Absent.wav\tKeep this direction\r')
        h('hcopy','-r',missing,':Missing')
        h('hattrib','-t','TEXT','-c','ttxt',':Missing')
    finally:
        h('humount')
import sys
sys.path.insert(0,str(root/'tools'))
from disc import wrap
disk.write_bytes(wrap(disk.read_bytes(),'Cue Tests'))
