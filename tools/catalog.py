"""Audit only the contiguous classic HFS layout emitted by our fresh hformat builds."""
import struct
from hashlib import sha256


def require(ok, detail):
    if not ok:
        raise ValueError('HFS package: ' + detail)


def scan(b, clean=False):
    """Return file identity, complete record metadata and fork hashes plus redundant words."""
    files, words, _ = _scan(b, clean)
    return files, words


def inventory(volume):
    """Index final files by their whole HFS paths, independent of hcopy."""
    files, _, folders = _scan(volume, True)
    require(folders.get(2, (None,))[0] == 1, 'root directory')
    result = {}
    for (parent, name), record in files.items():
        parts = [name]
        while parent != 2:
            # Fresh package trees are shallow. Bound bad parent cycles.
            require(parent in folders and len(parts) < 16, 'folder chain')
            parent, leaf = folders[parent]
            parts.append(leaf)
        require(all(p and b':' not in p for p in parts), 'path component')
        path = b':'.join(reversed(parts)).decode('mac_roman')
        require(path not in result, 'duplicate path')
        result[path] = record
    return result


def date_fields(volume):
    """Locate creation/modification pairs in a freshly packaged HFS volume."""
    dates = {}
    _scan(volume, True, dates=dates)
    for offset in (1024, len(volume)-1024):
        require(volume[offset:offset+2] == b'BD', 'master directory block')
        dates[offset+2] = 'volume'
    return dates


def _scan(b, clean, root_flags=None, dates=None):
    folders = {}
    first_slack = None

    def short(p):
        return struct.unpack_from('>H', b, p)[0]

    def long(p):
        return struct.unpack_from('>I', b, p)[0]

    m = 1024
    require(len(b) >= 4096 and len(b) % 2048 == 0 and b[m:m+2] == b'BD', 'volume')
    blocks, unit, start = short(m+18), long(m+20), short(m+28)*512
    bitmap = short(m+14)*512
    require(unit and not unit % 512 and start + blocks*unit <= len(b)-1024
            and 1536 <= bitmap and bitmap+(blocks+7)//8 <= start, 'allocation geometry')
    used = set()

    def extent(offset, length, physical):
        first, count = short(offset), short(offset+2)
        require(not any(b[offset+4:offset+12]) and first+count <= blocks
                and (count or not first) and length <= physical == count*unit, 'extent')
        for k in range(first, first+count):
            require(k not in used and b[bitmap+k//8] & (128 >> (k%8)), 'block ownership')
            used.add(k)
        return start+first*unit

    extent(m+134, long(m+130), long(m+130))
    size = long(m+146)
    tree = extent(m+150, size, size)
    require(size >= 1024 and short(tree+32) == 512 and long(tree+36)*512 == size
            and b[tree+8] == 1 and short(tree+10) == 3, 'catalog header')
    current = long(tree+24)
    seen, keys, files, words = set(), set(), {}, []
    prev = 0
    while current:
        require(current < size//512 and current not in seen, 'leaf chain')
        seen.add(current)
        s = tree+current*512
        count = short(s+10)
        require(b[s+8:s+10] == b'\xff\x01' and long(s+4) == prev and 1 <= count <= 123,
                'leaf header')
        offsets = [short(s+510-2*i) for i in range(count+1)]
        require(offsets[0] == 14 and offsets[-1] <= 510-2*count, 'offset table')
        if dates is not None and not prev:
            first_slack = (s+offsets[-1], s+510-2*count)
        for a, end in zip(offsets, offsets[1:]):
            require(end-a >= 10 and not (a|end)&1, 'record boundaries')
            key = s+a
            require(6 <= b[key] <= 37 and b[key] == ((b[key+6]+6)|1), 'catalog key')
            path = long(key+2), bytes(b[key+7:key+7+b[key+6]])
            require(path not in keys, 'duplicate key')
            keys.add(path)
            rec = key + ((b[key]+2)&~1)
            require(rec+2 <= s+end, 'record type')
            kind = short(rec)
            require(kind in (256,512,768,1024), 'record kind')
            if kind == 256:
                require(rec+10 <= s+end, 'directory record')
                folder = long(rec+6)
                require(folder not in folders, 'duplicate folder ID')
                folders[folder] = path
                if dates is not None:
                    require(rec+18 <= s+end, 'directory dates')
                    dates[rec+10] = 'directory'
                    if path[1] == b'Player' and folders.get(path[0]) == (2, b'Rehearsal'):
                        # The split left a 54-byte directory thread followed by
                        # the empty Player entry in the first leaf's free space.
                        # Both key lengths were cleared. Match the whole 14-byte
                        # key and 70-byte directory, never a prefix found elsewhere.
                        start, limit = first_slack
                        old = start + 54
                        created = bytes(b[rec+10:rec+14])
                        entry = (bytes(2) + bytes(b[key+2:rec+4]) + bytes(2)
                                 + bytes(b[rec+6:rec+10]) + created*2 + bytes(52))
                        if old+84 <= limit and b[old:old+84] == entry:
                            dates[old+24] = 'empty directory copy'
                if folder == 2 and root_flags is not None:
                    # dirUsrInfo starts with an eight-byte window rectangle.
                    require(rec+32 <= s+end, 'root Finder flags')
                    root_flags.append(rec+30)
            if kind != 512:
                continue
            require(rec+102 == s+end, 'file record size')
            if dates is not None:
                dates[rec+44] = 'file'
            meta = bytearray(b[rec:rec+102])
            hashes = []
            for word, ex in ((24,74),(34,86)):
                old = short(rec+word)
                if old:
                    require(not clean and old == short(rec+ex), 'invalid reserved start block')
                    words.append(rec+word)
                    meta[word:word+2] = bytes(2)
                length = long(rec+word+2)
                pos = extent(rec+ex, length, long(rec+word+6))
                hashes.append(sha256(b[pos:pos+length]).hexdigest())
            files[path] = bytes(meta), tuple(hashes)
        prev, current = current, long(s)
    require(prev == long(tree+28) and len(keys) == long(tree+20)
            and len(files) == long(m+84) and len(used)+short(m+34) == blocks,
            'catalog or allocation counts')
    return files, words, folders


def normalize(volume):
    flags = []
    files, words, _ = _scan(volume, False, flags)
    result = bytearray(volume)
    # hfsutils repeats the first extent start in two reserved words. Disk First Aid
    # requires zero. Never edit fork extents, source files or a user-supplied image.
    for p in words:
        result[p:p+2] = bytes(2)
    # Finder ignores the invisible Icon file until the volume's root
    # directory advertises kHasCustomIcon. Other media remain untouched.
    icon = files.get((2, b'Icon\r'))
    if icon:
        require(len(flags) == 1 and icon[0][4:13] == b'iconMACS\x40', 'custom icon metadata')
        result[flags[0]] |= 0x04
    require(scan(result, clean=True)[0] == files, 'fork or metadata change')
    return bytes(result)
