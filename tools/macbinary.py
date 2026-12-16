"""Preserve MacBinary forks when preparing a classic Finder bundle."""
import binascii

def prepare(data,name,bundle=False,*,custom_icon=False):
    if (len(data)<128 or data[65:69]!=b'APPL' or data[128:140]!=b'Joy!peffpwpc'
            or binascii.crc_hqx(data[:124],0)!=int.from_bytes(data[124:126],'big')):
        raise ValueError(f'Invalid MacBinary for {name}')
    b=bytearray(data)
    title=name.encode('mac_roman')
    if not 1<=len(title)<=31 or ':' in name:
        raise ValueError(name)
    b[1:65]=bytes([len(title)])+title.ljust(63,b'\0')
    if bundle:
        b[73]=(b[73]|0x20)&~1
    if custom_icon:
        b[73] |= 0x04  # kHasCustomIcon in the high byte of fdFlags
    b[122:124]=bytes([129,129])
    b[124:126]=binascii.crc_hqx(b[:124],0).to_bytes(2,'big')
    return bytes(b)
