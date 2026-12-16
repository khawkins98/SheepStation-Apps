"""Cross-check the real publisher output against the guest parser."""
import os
from pathlib import Path
import tempfile
import time
import subprocess
import sys

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from station import permission, record, publish, lease_info

os.environ['TZ']='UTC'
time.tzset()
now=0xe0000000-2082844800
payload=record('Atlas',2**31,True,now)
subprocess.run(['build/station'],input=payload,check=True)
with tempfile.TemporaryDirectory() as root:
    root=Path(root)
    image=root/'fixture'
    image.write_bytes(b'unchanged')
    lease=root/'lease'
    lease.write_text(f'label=test\ndry_run=0\nata_clone_source={image}\nenv=NS_M18_ATA_IMAGE={image}\nemu_pid={os.getpid()}\nrundir=here\nemu_start=1\n')
    assert lease_info(lease,image,'test')[0]==os.getpid()
    for disk,name in [(image,'other'),(root/'other','test')]:
        try:
            lease_info(lease,disk,name)
        except ValueError:
            continue
        raise AssertionError('Accepted unrelated slot')
    target=root/'Station Disk'
    target.symlink_to(image)
    publish(root,payload)
    assert image.read_bytes()==b'unchanged' and target.read_bytes()==payload
    publish(root,record('Atlas',2**31,False,now))
    assert target.read_bytes()[12:]==bytes(36)

    permit=root/'grant'
    assert not permission(permit)
    permit.write_bytes(b'disk-info-v1\n')
    permit.chmod(0o600)
    assert permission(permit)
    link=root/'shortcut'
    link.symlink_to(permit)
    assert not permission(link)
    permit.chmod(0o666)
    assert not permission(permit)
    permit.chmod(0o600)
    permit.write_bytes(b'disk-info-v1\nX')
    assert not permission(permit)
