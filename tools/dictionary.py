"""Generate English AppleScript terminology. Inside Macintosh, IAC, listing 8-1."""
from pathlib import Path
import struct
events=[
 ('armed cue','read','Return the one-based cue number and filename'),
 ('advance cue','next','Arm the following cue without playing it'),
 ('stop playback','stop','Stop audio and return the armed cue'),
]
data=bytearray()
def word(n):data.extend(struct.pack('>H',n))
def text(value):
    raw=value.encode('ascii')
    data.append(len(raw))
    data.extend(raw)
def align():
    if len(data)%2:data.append(0)
word(256);word(0);word(0);word(1)
text('CueSheet');text('Control a running rehearsal');align()
data.extend(b'CuSh');word(1);word(1);word(len(events))
for name,verb,desc in events:
    text(name);text(desc);align()
    data.extend(b'CuSh'+verb.encode()+b'TEXT')
    text('Cue number, tab and filename');align();word(0)
    data.extend(b'null');text('');align();word(0);word(0)
word(0);word(0);word(0)
out='data \'aete\' (0, "CueSheet") {\n'
for i in range(0,len(data),32):
    out+=' $"'+data[i:i+32].hex().upper()+'"\n'
(Path(__file__).resolve().parents[1]/'apps/CueSheet/Dictionary.r').write_text(out+'};\n')
