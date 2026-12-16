/* Host-only contract test, simulating ordered Sound Manager buffer releases.
   A guest recording is still required to check actual callback scheduling. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef int32_t LONGINT,Fixed;
typedef short OSErr;
typedef char *Ptr;
typedef struct { uint8_t *bytes; unsigned size; } FSSpec;
typedef struct {
    LONGINT dbNumFrames,dbFlags,dbUserInfo[2];
    uint8_t dbSoundData[1];
} SndDoubleBuffer,*SndDoubleBufferPtr;
typedef void *SndChannelPtr;
typedef struct {
    short dbhNumChannels,dbhSampleSize,dbhCompressionID,dbhPacketSize;
    Fixed dbhSampleRate;
    SndDoubleBufferPtr dbhBufferPtr[2];
    void (*dbhDoubleBack)(SndChannelPtr,SndDoubleBufferPtr);
} SndDoubleBufferHeader;
typedef struct { bool scChannelBusy; } SCStatus;
enum {noErr=0,paramErr=-50,ioErr=-36,memFullErr=-108,fsRdPerm=1,fsFromStart=1,
      dbBufferReady=1,dbLastBuffer=4,sampledSynth=5};
#define pascal
#define NewSndDoubleBackUPP(fn) (fn)
#define DisposeSndDoubleBackUPP(fn) ((void)(fn))
#define NewPtrClear(n) calloc(1,n)
#define DisposePtr(p) free(p)

static FSSpec *fd;
static unsigned pos;
static OSErr FSpOpenDF(FSSpec *file,int mode,short *ref){
    assert(!fd&&mode==fsRdPerm);
    *ref=1;fd=file;pos=0;
    return 0;
}
static OSErr GetEOF(short ref,LONGINT *size){
    assert(ref==1);*size=fd->size;return 0;
}
static OSErr SetFPos(short ref,int mode,LONGINT offset){
    assert(ref==1&&mode==fsFromStart&&offset>=0);
    pos=offset;return 0;
}
static OSErr readExact(short ref,void *dst,LONGINT n){
    assert(ref==1&&n>=0&&n<=131072);
    if(pos+n>fd->size)return ioErr;
    memcpy(dst,fd->bytes+pos,n);pos+=n;return 0;
}
static OSErr closeRef(short *ref,OSErr e){
    if(*ref){assert(fd);*ref=0;fd=NULL;}
    return e;
}
static OSErr SndNewChannel(SndChannelPtr *channel,int which,int flags,void *routine){
    assert(which==sampledSynth&&flags==0xc0&&!routine);*channel=&pos;return 0;
}
static OSErr SndPlayDoubleBuffer(SndChannelPtr channel,SndDoubleBufferHeader *h){
    assert(channel&&h->dbhDoubleBack);return 0;
}
static void SndDisposeChannel(SndChannelPtr channel,bool immediate){
    assert(channel&&immediate);
}
static OSErr SndChannelStatus(SndChannelPtr channel,int bytes,SCStatus *st){
    assert(channel&&bytes==sizeof(*st));st->scChannelBusy=true;return 0;
}
#include "CueStream.h"

static void put32(uint8_t *p,unsigned n){
    for(int i=0;i<4;i++){p[i]=n&255;n>>=8;}
}
static FSSpec fixture(unsigned frames){
    static const uint8_t header[]={
        'R','I','F','F',0,0,0,0,'W','A','V','E','J','U','N','K',1,0,0,0,33,0,
        'f','m','t',' ',16,0,0,0,1,0,2,0,68,172,0,0,16,177,2,0,4,0,16,0,
        'd','a','t','a',0,0,0,0};
    unsigned bytes=sizeof header+frames*4;
    uint8_t *ptr=malloc(bytes);assert(ptr);
    memcpy(ptr,header,sizeof header);
    put32(ptr+4,bytes-8);put32(ptr+sizeof(header)-4,frames*4);
    for(unsigned i=0;i<frames;i++)put32(ptr+sizeof(header)+i*4,i*997u);
    return (FSSpec){ptr,bytes};
}
static void trial(unsigned count,int fault){
    FSSpec file=fixture(count);
    SndChannelPtr channel=NULL;
    unsigned rate=0,frames=0,peaks[300];
    int stream=0;
    assert(!cueStreamCheck(&file)&&!fd);
    assert(!cueStreamStart(&file,&channel,NULL,&rate,&frames,peaks,&stream));
    if(count<=524288){
        assert(!stream&&!fd&&!channel);
    }else{
        assert(channel&&stream&&fd&&rate==44100&&frames==count);
        unsigned consumed=0;
        SndDoubleBufferHeader *h=&cueStream.header;
        for(unsigned n=0;consumed<count;n++){
            SndDoubleBufferPtr b=h->dbhBufferPtr[n&1];
            assert((b->dbFlags&dbBufferReady)&&b->dbNumFrames>0);
            uint16_t *pcm=(uint16_t *)((uint8_t*)b+offsetof(SndDoubleBuffer,dbSoundData));
            for(int i=0;i<b->dbNumFrames;i++){
                unsigned v=consumed++*997u;
                assert(*pcm++==(v&65535)&&*pcm++==(v>>16));
            }
            assert(consumed<=count);
            assert(!!(b->dbFlags&dbLastBuffer)==(consumed==count));
            b->dbFlags&=~dbBufferReady;
            h->dbhDoubleBack(channel,b);
            if(fault){
                if(fault==1)file.size=pos;
                else h->dbhDoubleBack(channel,h->dbhBufferPtr[1]);
                assert(cueStreamPump(channel)==ioErr);
                break;
            }
            assert(!cueStreamPump(channel));
        }
        if(!fault)assert(cueStreamQueued()&&consumed==count);
        SndDisposeChannel(channel,true);
        cueStreamClose();assert(!fd);
    }
    file.size--;
    assert(cueStreamCheck(&file)==paramErr&&!fd);
    free(file.bytes);
}
int main(void){
    trial(524288,0);trial(524289,0);trial(793917,0);trial(1048576,0);
    trial(793917,1);trial(793917,2);
    puts("PCM stream passed boundary, odd RIFF padding, ordered recycling, tail, truncation and late refill checks");
    return 0;
}
