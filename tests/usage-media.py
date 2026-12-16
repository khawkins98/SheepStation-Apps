"""Private HFS workflow disc. Input lengths are the independent scan oracle."""
import binascii
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from disc import wrap
from verify import sha

root=Path(__file__).resolve().parents[1]
suite=root/'out/suite'
large='--large' in sys.argv
samples=3072 if large else 320
depth=66 if '--over-depth' in sys.argv else 34
disk=root/'build'/('Investigation.dsk' if large else 'Survey.dsk')
apps=['SheepShell','SheepDisk','ScriptDeck','SheepMonitor']
with tempfile.TemporaryDirectory() as temp:
    work=Path(temp)
    def h(*args):
        subprocess.run(args,env=dict(os.environ,HOME=temp),check=True)
    with disk.open('wb') as f:
        f.truncate(12*1024*1024)
    h('hformat','-l','Survey CD',disk)
    try:
        h('hmkdir',':Tools',':Survey',':Too deep')
        if large:
            (work/'Invalid').write_bytes(b'SDU1'+bytes(120))
            h('hcopy','-r',work/'Invalid',':Tools:Invalid')
        for app in apps[:3]:
            h('hcopy','-m',suite/(app+'.bin'),':Tools:'+app)
        # One real app plus an inert resource-heavy file and a deliberately
        # unresolved Finder alias. The alias flag must survive HFS import.
        app=(suite/'SheepMonitor.bin').read_bytes()
        h('hcopy','-m',suite/'SheepMonitor.bin',':Survey:SheepMonitor')
        def fork(i):
            return int.from_bytes(app[i:i+4],'big')
        def fixture(name,flags,data,resource):
            header=bytearray(128)
            header[1]=len(name)
            header[2:2+len(name)]=name.encode()
            header[65:73]=b'alisMACS' if flags else b'BINA????'
            header[73]=flags
            header[83:87]=len(data).to_bytes(4,'big')
            header[87:91]=len(resource).to_bytes(4,'big')
            header[122:124]=bytes([129,129])
            header[124:126]=binascii.crc_hqx(header[:124],0).to_bytes(2,'big')
            def pad(b):
                return b+bytes(-len(b)%128)
            mb=work/(name+'.bin')
            mb.write_bytes(header+pad(data)+pad(resource))
            h('hcopy','-m',mb,':Survey:'+name)
            check=work/(name+'.copy')
            h('hcopy','-m',':Survey:'+name,check)
            if check.read_bytes()[73]!=flags:
                raise ValueError('Lost flags')
        fixture('Swatches',0,b'colors',bytes(131072))
        fixture('Missing alias',128,b'',b'')
        # A literal slash is legal on HFS. No host filename uses it.
        (work/'file').write_bytes(b'12345')
        h('hcopy','-r',work/'file',':Survey:Ink/Proof')
        h('hcopy','-r',work/'file',':Survey:Read me')
        deep=':Survey'
        for i in range(10):
            deep+=':Level '+str(i)
            h('hmkdir',deep)
        h('hcopy','-r',work/'file',deep+':Read me')
        files=[]
        for i in range(samples):
            p=work/f'Sample {i:03}'
            p.write_bytes(bytes(i))
            files.append(p)
        for i in range(0,samples,256):
            h('hcopy','-r',*files[i:i+256],deep+':')
        deep=':Too deep'
        for i in range(depth):
            deep+=':D'
            h('hmkdir',deep)
    finally:
        h('humount')
    disk.write_bytes(wrap(disk.read_bytes(),'Survey CD'))
    expected=dict(entries=samples+16,data=fork(83)+6+15+sum(range(samples)),
                  resource=fork(87)+131072,largest='Swatches',
                  applications={a:sha((suite/(a+'.bin')).read_bytes()) for a in apps},
                  disc=sha(disk.read_bytes()))
    print(json.dumps(expected,indent=2))
