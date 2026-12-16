"""Driver-free data disc, matching the layout of SheepStation's Guest Tools media."""
import struct
from catalog import normalize

def wrap(volume, label):
    # The classic CD driver rejected bare HFS even when hfsutils could read it.
    # Reserve 64 logical blocks for the driver descriptor and partition map.
    if len(volume)%2048 or volume[1024:1026]!=b'BD':
        raise ValueError('Expected sector-aligned classic HFS')
    blocks=len(volume)//512
    header=bytearray(64*512)
    struct.pack_into('>2sHI',header,0,b'ER',512,blocks+64)
    struct.pack_into('>2s2xIII32s32sIII',header,512,b'PM',1,64,blocks,
                     label.encode('mac_roman'),b'Apple_HFS',0,blocks,0x40000077)
    return bytes(header)+normalize(volume)
