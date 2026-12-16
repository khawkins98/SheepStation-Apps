#pragma once
#include <stdint.h>
#include <string.h>
typedef unsigned char U8;
typedef struct {const U8 *data; unsigned rate,frames,bits,channels;} Audio;
static unsigned le16(const U8 *p){return p[0]+256u*p[1];}
static unsigned le32(const U8 *p){return le16(p)+(le16(p+2)<<16);}
static int parse(Audio *a,const U8 *p,unsigned len){
 unsigned step=0;
 memset(a,0,sizeof(*a));
 if(len<12 || memcmp(p,"RIFF",4)||memcmp(p+8,"WAVE",4)||le32(p+4)>len-8)return 0;
 len=le32(p+4)+8;
 for(unsigned pos=12;pos+8<=len;){
  const U8 *q=p+pos+8;
  unsigned n=le32(q-4);
  if(n>len-pos-8)return 0;
  if(!memcmp(q-8,"fmt ",4)){
   if(n<16||le16(q)!=1)return 0;
   a->channels=le16(q+2);a->rate=le32(q+4);a->bits=le16(q+14);
   step=a->channels*(a->bits/8);
   if((a->bits!=8&&a->bits!=16)||a->channels<1||a->channels>2||
      a->rate<8000||a->rate>48000||le16(q+12)!=step)return 0;
  }else if(!memcmp(q-8,"data",4)&&step){
   a->frames=n/step;a->data=q;
   return n%step==0&&a->frames&&a->frames<=524288;
  }
  pos+=8+n+(n&1);
 }
 return 0;
}
static void decode(Audio a,int16_t *out){
 for(unsigned i=0;i<a.frames;i++){
  for(unsigned j=0;j<a.channels;j++){
   *out++=a.bits==8?(*a.data-128)*256:(int16_t)le16(a.data);
   a.data+=a.bits/8;
  }
  if(a.channels==1){*out=out[-1];out++;}
 }
}
