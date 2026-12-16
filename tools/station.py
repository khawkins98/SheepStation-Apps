"""Publish an optional ATA image label and byte length for an owned test slot."""
import argparse
import os
from pathlib import Path
import re
import signal
import stat
import struct
import tempfile
import time


def record(label, length, enabled, now):
    if not re.fullmatch('[A-Za-z0-9_-]{1,16}', label) or not 0 < length < 2**64:
        raise ValueError('Invalid disk description')
    # Classic Mac local wall clock, same epoch as TimeToMacTime.
    stamp = int(now) + 2082844800 + time.localtime(now).tm_gmtoff
    return struct.pack('>4sBBHI16s20s', b'SSDI', 1, int(enabled), 0, stamp,
                       label.encode() if enabled else b'',
                       str(length).encode() if enabled else b'')


def lease_info(lease, image, owner):
    fields = dict(line.split('=',1) for line in lease.read_text().splitlines() if '=' in line)
    if ('end' in fields or fields.get('label') != owner or fields.get('dry_run') != '0'
            or fields.get('ata_clone_path') or fields.get('ata_clone_source') != str(image)
            or 'NS_M18_ATA_IMAGE='+str(image) not in fields.get('env','').split()):
        raise ValueError('Expected a live owned slot with an explicit disposable ATA image')
    pid = int(fields['emu_pid'])
    if pid <= 1:
        raise ValueError('Missing live emulator')
    os.kill(pid, 0)
    return pid, fields['rundir'], fields['emu_start']


def permission(permit):
    # A guest-created hard link must not stand in for the host-only grant.
    try:
        fd = os.open(permit, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
    except OSError:
        return False
    try:
        info = os.fstat(fd)
        return (stat.S_ISREG(info.st_mode) and info.st_uid == os.getuid()
                and info.st_nlink == 1 and not info.st_mode & 0o022
                and os.read(fd,14) == b'disk-info-v1\n')
    except OSError:
        return False
    finally:
        os.close(fd)


def publish(directory, payload):
    # The guest can modify its share. Never open existing entries for writing.
    with tempfile.NamedTemporaryFile(dir=directory, delete=False) as f:
        f.write(payload)
    os.replace(f.name, directory/'Station Disk')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('lease','image','share','permit'):
        parser.add_argument('--'+name, type=Path, required=True)
    parser.add_argument('--owner',required=True)
    parser.add_argument('--label',required=True)
    args = parser.parse_args()
    share = args.share.resolve(strict=True)
    image = args.image.resolve(strict=True)
    if (share.stat().st_uid!=os.getuid() or share.stat().st_mode & 0o077
            or any(p.resolve().is_relative_to(share) for p in (image,args.permit,args.lease))):
        parser.error('Use a private dedicated share, separate from host inputs')
    target = share/'Station Disk'
    if os.path.lexists(target):
        parser.error('Refusing to replace an existing Station Disk')
    session = lease_info(args.lease,image,args.owner)
    # Do not publish into a different private directory by mistake.
    prefs = (Path(session[1])/'prefs').read_text().splitlines()
    if [line for line in prefs if line.startswith('extfs ')] != ['extfs '+str(share)]:
        parser.error('Share does not match the live slot preferences')
    share_identity = share.stat()
    identity = image.stat()
    if not stat.S_ISREG(identity.st_mode):
        parser.error('Expected an ordinary image file')
    def stop(*_):
        raise SystemExit(0)
    signal.signal(signal.SIGTERM,stop)
    try:
        while lease_info(args.lease,image,args.owner)==session:
            current = image.stat()
            if (not os.path.samestat(identity,current)
                    or not os.path.samestat(share_identity,share.lstat())
                    or share.stat().st_mode & 0o077):
                break
            # The permit is outside the guest tree. Absence and malformed
            # grants publish no label or size. No guest requests are processed.
            allowed = permission(args.permit)
            publish(share,record(args.label,current.st_size,allowed,time.time()))
            time.sleep(2)
    finally:
        if os.path.samestat(share_identity,share.lstat()):
            target.unlink(missing_ok=True)


if __name__=='__main__':
    main()
