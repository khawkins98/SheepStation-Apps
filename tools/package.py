"""Build a new HFS volume in a file with hfsutils and an isolated working directory."""
from pathlib import Path
import tempfile, os, sys, json, shutil, subprocess
from verify import CLIPS, FILES, inspect_app, sha, verify
from disc import wrap
from volume_icon import install as install_icon
from macbinary import prepare

root=Path(__file__).resolve().parents[1]
def image(stage):
    app=stage/'CueSheet.bin'
    original=inspect_app(app.read_bytes())
    disk=stage/'CueSheet.dsk'
    with disk.open('xb') as f:
        f.truncate(8*1024*1024)
    with tempfile.TemporaryDirectory() as work:
        def h(*cmd):
            subprocess.run(cmd,check=True,env=dict(os.environ, HOME=work))
        h('hformat','-l','CueSheet Media',str(disk))
        try:
            install_icon(h, Path(work), 'music')
            h('hmkdir',':Rehearsal')
            h('hmkdir',':Rehearsal:Player')
            h('hmkdir',':Rehearsal:Cues')
            dest=':Rehearsal:Player:CueSheet'
            h('hcopy','-m',app,dest)
            copy=Path(work)/'copy.bin'
            h('hcopy','-m',dest,copy)
            if inspect_app(copy.read_bytes())!=original:
                raise ValueError('HFS application metadata or fork mismatch')
            for clip in CLIPS:
                source=stage/'Cues'/clip
                dest=':Rehearsal:Cues:'+clip
                h('hcopy','-r',source,dest)
                h('hattrib','-t','WAVE','-c','TVOD',dest)
                h('hcopy','-r',dest,Path(work)/clip)
                if (Path(work)/clip).read_bytes()!=source.read_bytes():
                    raise ValueError('HFS audio mismatch')
        finally:
            h('humount')
    disk.write_bytes(wrap(disk.read_bytes(),"CueSheet Media"))
    return original

with tempfile.TemporaryDirectory(dir=root/'build') as temp:
    stage=Path(temp)
    (stage/"CueSheet.bin").write_bytes(prepare((root/"build/CueSheet.bin").read_bytes(),"CueSheet",True))
    subprocess.run([sys.executable,root/'tools/samples.py',stage/'Cues'],check=True)
    metadata=image(stage)
    rev=subprocess.check_output(['git','rev-parse','HEAD'],cwd=root,text=True).strip()
    dirty=bool(subprocess.check_output(['git','status','--porcelain'],cwd=root))
    info=dict(application=metadata,revision=rev,dirty=dirty,
              compiler=(root/'tools/retro68.lock').read_text().strip(),
              files={p:sha((stage/p).read_bytes()) for p in FILES})
    manifest=stage/'manifest.json'
    manifest.write_text(json.dumps(info,indent=2,sort_keys=True)+'\n')
    pin=verify(stage)
    (stage/'SHA256SUMS').write_text(''.join(f'{v}  {k}\n' for k,v in info['files'].items())+f'{pin}  manifest.json\n')
    out=root/'out'
    out.mkdir(exist_ok=True)
    for name in [*FILES,'SHA256SUMS','manifest.json']:
        (out/name).parent.mkdir(exist_ok=True)
        os.replace(stage/name,out/name)
    print('Verified manifest',verify(out,pin))
