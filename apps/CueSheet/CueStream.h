#pragma once
#include "CuePCM.h"
#include <stddef.h>

/* Two 32 K-frame buffers give the main loop at least 682 ms to refill at
   48 kHz. Only the interrupt callback increments the release count. Never
   read a file, move memory or touch the UI on the interrupt stack. */
enum { CueBlock=32768, CueMaxFrames=14000000 };
typedef struct {
    short ref;
    Audio format;
    unsigned step, loaded, recycled;
    unsigned *peaks;
    SndDoubleBufferHeader header;
    volatile unsigned released;
} CueStreamState;
static CueStreamState cueStream;

static pascal void cueReleased(SndChannelPtr chan,SndDoubleBufferPtr buffer){
    (void)chan;(void)buffer;
    ++cueStream.released;
}

/* Seek over ancillary chunks, including the RIFF pad byte. Keep all offsets
   within the signed Classic File Manager range and cap metadata traversal. */
static OSErr cueStreamRead(short ref,unsigned pos,U8 *to,LONGINT n){
    OSErr e=SetFPos(ref,fsFromStart,(LONGINT)pos);
    return e?e:readExact(ref,to,n);
}
static OSErr cueStreamInfo(short ref,Audio *fmt,unsigned *step,unsigned *size){
    U8 b[16];
    LONGINT eof=0;
    OSErr e=GetEOF(ref,&eof);
    if(e)return e;
    if(eof<12)return paramErr;
    e=cueStreamRead(ref,0,b,12);
    if(e)return e;
    if(memcmp(b,"RIFF",4)||memcmp(b+8,"WAVE",4)||le32(b+4)>(unsigned)eof-8)return paramErr;
    unsigned end=le32(b+4)+8,pos=12;
    *size=(unsigned)eof;
    *step=0;
    memset(fmt,0,sizeof *fmt);
    for(unsigned chunks=0;chunks<256&&pos+8<=end;++chunks){
        e=cueStreamRead(ref,pos,b,8);
        if(e)return e;
        unsigned n=le32(b+4);
        pos+=8;
        if(n>end-pos)return paramErr;
        if(!memcmp(b,"fmt ",4)){
            if(n<16)return paramErr;
            e=cueStreamRead(ref,pos,b,16);
            if(e)return e;
            fmt->rate=le32(b+4);
            fmt->channels=le16(b+2);
            fmt->bits=le16(b+14);
            *step=fmt->channels*(fmt->bits/8);
            if(le16(b)!=1||fmt->rate<8000||fmt->rate>48000||
               fmt->channels<1||fmt->channels>2||(fmt->bits!=8&&fmt->bits!=16)||
               le16(b+12)!=*step)return paramErr;
        }else if(!memcmp(b,"data",4)&&*step){
            fmt->frames=n/ *step;
            /* 300 waveform columns times the largest accepted frame count
               must fit the 32-bit unsigned display arithmetic. */
            if(n% *step||!fmt->frames||fmt->frames>CueMaxFrames)return paramErr;
            return SetFPos(ref,fsFromStart,(LONGINT)pos);
        }
        pos+=n+(n&1);
    }
    return paramErr;
}
static OSErr cueStreamCheck(FSSpec *file){
    short ref=0;
    Audio fmt;
    unsigned step,size;
    OSErr e=FSpOpenDF(file,fsRdPerm,&ref);
    if(!e)e=cueStreamInfo(ref,&fmt,&step,&size);
    return closeRef(&ref,e);
}
static OSErr cueStreamFill(unsigned slot){
    CueStreamState *s=&cueStream;
    SndDoubleBufferPtr b=s->header.dbhBufferPtr[slot];
    static U8 input[CueBlock*4];
    Audio a=s->format;
    a.frames-=s->loaded;
    if(a.frames>CueBlock)a.frames=CueBlock;
    if(!a.frames)return noErr;
    OSErr e=readExact(s->ref,input,(LONGINT)(a.frames*s->step));
    if(e)return e;
    a.data=input;
    int16_t *pcm=(int16_t *)((U8 *)b+offsetof(SndDoubleBuffer,dbSoundData));
    decode(a,pcm);
    for(unsigned i=0;i<a.frames;i++){
        int sample=pcm[i*2];
        unsigned v=sample<0?-sample:sample;
        unsigned *peak=s->peaks+(i+s->loaded)*300/s->format.frames;
        if(v>*peak)*peak=v;
    }
    s->loaded+=a.frames;
    b->dbNumFrames=a.frames;
    /* Publish only fully decoded frames. dbLastBuffer can be a short tail. */
    __asm__ volatile("":::"memory");
    ((volatile SndDoubleBuffer *)b)->dbFlags=dbBufferReady|
        (s->loaded==s->format.frames?dbLastBuffer:0);
    return noErr;
}
static int cueStreamQueued(void){
    return !cueStream.ref||cueStream.loaded==cueStream.format.frames;
}
static OSErr cueStreamPump(SndChannelPtr channel){
    if(cueStreamQueued())return noErr;
    unsigned pending=cueStream.released-cueStream.recycled;
    /* Stop on missed deadlines rather than reusing stale material. */
    if(pending>1)return ioErr;
    if(!pending){
        SCStatus info;
        OSErr e=SndChannelStatus(channel,sizeof info,&info);
        if(e)return e;
        return info.scChannelBusy?noErr:ioErr;
    }
    OSErr e=cueStreamFill(cueStream.recycled&1);
    if(!e)++cueStream.recycled;
    return e;
}
/* Dispose the channel before releasing either interrupt-visible buffer. */
static void cueStreamClose(void){
    SndDoubleBufferHeader *h=&cueStream.header;
    if(h->dbhDoubleBack)DisposeSndDoubleBackUPP(h->dbhDoubleBack);
    for(unsigned i=0;i<2;++i){
        if(h->dbhBufferPtr[i])DisposePtr((Ptr)h->dbhBufferPtr[i]);
    }
    closeRef(&cueStream.ref,noErr);
    memset(&cueStream,0,sizeof cueStream);
}
static OSErr cueStreamStart(FSSpec *file,SndChannelPtr *channel,short *samples,
                            unsigned *rate,unsigned *frames,unsigned *peaks,int *streaming){
    (void)samples;
    CueStreamState *s=&cueStream;
    *streaming=0;
    if(s->ref||*channel)return paramErr;
    unsigned size=0;
    OSErr e=FSpOpenDF(file,fsRdPerm,&s->ref);
    if(!e)e=cueStreamInfo(s->ref,&s->format,&s->step,&size);
    if(e||(s->format.frames<=524288&&size<=3145728)){
        cueStreamClose();
        return e;
    }
    s->peaks=peaks;
    memset(peaks,0,300*sizeof *peaks);
    SndDoubleBufferHeader *h=&s->header;
    h->dbhNumChannels=2;
    h->dbhSampleSize=16;
    h->dbhSampleRate=(Fixed)(s->format.rate<<16);
    h->dbhDoubleBack=NewSndDoubleBackUPP(cueReleased);
    if(!h->dbhDoubleBack)e=memFullErr;
    for(unsigned i=0;!e&&i<2;++i){
        h->dbhBufferPtr[i]=(SndDoubleBufferPtr)NewPtrClear(
            (LONGINT)(sizeof(SndDoubleBuffer)+CueBlock*4));
        if(!h->dbhBufferPtr[i])e=memFullErr;
        else e=cueStreamFill(i);
    }
    if(!e)e=SndNewChannel(channel,sampledSynth,0xc0,NULL);
    if(!e)e=SndPlayDoubleBuffer(*channel,h);
    if(e){
        if(*channel)SndDisposeChannel(*channel,true);
        *channel=NULL;
        cueStreamClose();
        return e;
    }
    *streaming=1;
    *rate=s->format.rate;
    *frames=s->format.frames;
    return noErr;
}
