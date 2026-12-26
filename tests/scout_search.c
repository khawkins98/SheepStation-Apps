#include <assert.h>
#include "../apps/Scout/Search.h"
int main(void){
    WaveInfo info;
    unsigned char wav[36]="RIFFxxxxWAVEfmt ";
    wav[16]=16;wav[20]=1;wav[22]=2;wav[24]=68;wav[25]=172;wav[34]=16;
    assert(!waveInfo(wav,35,&info)&&waveInfo(wav,36,&info));
    assert(info.rate==44100&&info.channels==2&&info.bits==16);
    wav[20]=3;assert(!waveInfo(wav,36,&info));
    Search a={{'S','c','S','1'},3,1,"lunar"},b=a;
    assert(sizeof a==38&&sameSearch(&a,&b));
    b.channel=2;assert(!sameSearch(&a,&b));
    b=a;b.both=0;assert(!sameSearch(&a,&b));
    b=a;b.name[0]=0;assert(validSearch(&b)&&!sameSearch(&a,&b));
    b=a;b.both=2;assert(!validSearch(&b));
    b=a;b.channel=4;assert(!validSearch(&b));
    b=a;b.signature[3]='2';assert(!validSearch(&b));
    b=a;b.name[0]='\r';assert(!validSearch(&b));
    memset(a.name,'x',sizeof a.name);assert(!validSearch(&a));
    a.name[31]=0;assert(validSearch(&a));
    a.signature[3]='2';a.both=63;assert(validSearch(&a));
    b=a;b.both=62;assert(!sameSearch(&a,&b));
    a.both=64;assert(!validSearch(&a));
    assert(inRange(0,0,0,0,0));
    assert(!inRange(1,0,102399,0,0)&&inRange(1,0,102400,0,0));
    assert(!inRange(2,0,1048575,0,0)&&inRange(3,0,10485760,0,0));
    assert(inRange(0,1,0,1,86401)&&!inRange(0,1,0,1,86402));
    assert(!inRange(0,2,0,0,1)&&!inRange(0,3,0,2,1));
    assert(inRange(0,2,0,100,604900)&&!inRange(0,3,0,1,2592002));
}
