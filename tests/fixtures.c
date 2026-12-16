#include <assert.h>
#include <stdio.h>
#include "CueParse.h"
#include "CuePCM.h"

int main(void) {
    char path[256], note[256], row[260];
    assert(cue_parse("::Cues:Bell.wav\tStand by", path, note));
    assert(!cue_parse("clip\tline\rnext", path, note));
    assert(!cue_parse("clip\ta\tb", path, note));
    assert(!cue_parse("\tbad", path, note));
    memset(row, 'x', 256);
    strcpy(row+256,"\ty");
    assert(!cue_parse(row,path,note));
    assert(!strcmp(note,"Stand by") && !strcmp(path,"::Cues:Bell.wav"));
    strcpy(row+255,"\ty");
    assert(cue_parse(row,path,note));
    unsigned char wav[]={
      'R','I','F','F',38,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,
      1,0,1,0,64,31,0,0,64,31,0,0,1,0,8,0,'d','a','t','a',2,0,0,0,0,255
    };
    Audio a;
    int16_t out[4];
    assert(parse(&a,wav,sizeof wav) && a.frames==2);
    decode(a,out);
    assert(out[0]==-32768 && out[1]==out[0] && out[2]==32512 && out[3]==out[2]);
    for(unsigned n=0;n<sizeof wav;++n)assert(!parse(&a,wav,n));
    wav[40]=3;
    assert(!parse(&a,wav,sizeof wav));
    puts("Passed score, boundary, PCM and truncation tests");
}
