#pragma once
#include <string.h>

/* Byte fields keep the preference independent of compiler alignment. */
enum { SearchCount=4 };
typedef struct {
    char signature[4];
    unsigned char channel,both;
    char name[32];
} Search;
static int validSearch(const Search *s){
    if(s->channel>3)return 0;
    /* Version 1 stores only Both forks. Version 2 also stores recursion
       in bit 1, size in 2-3 and age in 4-5. Reject reserved bits. */
    if(s->both<2 ? memcmp(s->signature,"ScS1",4) :
       (s->both>63||memcmp(s->signature,"ScS2",4)))return 0;
    for(unsigned i=0;i<sizeof s->name;i++){
        unsigned char c=s->name[i];
        if(!c)return 1;
        if(c<32||c==127)return 0;
    }
    return 0;
}
static int sameSearch(const Search *a,const Search *b){
    return validSearch(a)&&validSearch(b)&&a->channel==b->channel&&
           a->both==b->both&&!strcmp(a->name,b->name);
}

/* The preset values index the menu and the packed preferences. */
static int inRange(unsigned size, unsigned age, unsigned long bytes,
                   unsigned long modified, unsigned long now){
    static const unsigned long min[]={0,100UL*1024,1024UL*1024,10UL*1024*1024};
    static const unsigned long days[]={0,1,7,30};
    if(size>=4||age>=4||bytes<min[size])return 0;
    return !age||(modified&&modified<=now&&now-modified<=days[age]*86400UL);
}

/* Read only the fixed PCM format chunk at the start of a WAV. This is
   metadata for the preview, not validation of the complete recording. */
typedef struct {unsigned long rate;unsigned channels,bits;} WaveInfo;
static unsigned waveWord(const unsigned char *p){return p[0]+256u*p[1];}
static int waveInfo(const unsigned char *p,unsigned n,WaveInfo *out){
    if(n<36||memcmp(p,"RIFF",4)||memcmp(p+8,"WAVEfmt ",8)||
       waveWord(p+16)<16||waveWord(p+20)!=1)return 0;
    out->channels=waveWord(p+22);out->bits=waveWord(p+34);
    out->rate=waveWord(p+24)+65536UL*waveWord(p+26);
    return out->channels&&out->channels<=8&&out->bits&&out->bits<=32&&
           out->rate&&out->rate<=384000;
}
