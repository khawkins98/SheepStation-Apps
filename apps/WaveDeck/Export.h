#pragma once
#include <stdint.h>
#include <string.h>

/* WaveDeck stores signed stereo pairs, including a duplicate right sample
   for mono. Write little-endian PCM without rounding or resampling. */
static void waveWord(unsigned char *dst,unsigned value){
 dst[0]=value;dst[1]=value>>8;
}
static void waveLong(unsigned char *dst,unsigned value){
 waveWord(dst,value);waveWord(dst+2,value>>16);
}
static void waveHeader(unsigned char *dst,unsigned count,unsigned hz,unsigned lanes){
 unsigned step=lanes*2,bytes=count*step;
 memcpy(dst,"RIFF",4);waveLong(dst+4,36+bytes);
 memcpy(dst+8,"WAVEfmt ",8);waveLong(dst+16,16);
 waveWord(dst+20,1);waveWord(dst+22,lanes);
 waveLong(dst+24,hz);waveLong(dst+28,hz*step);
 waveWord(dst+32,step);waveWord(dst+34,16);
 memcpy(dst+36,"data",4);waveLong(dst+40,bytes);
}
static void waveBlock(unsigned char *dst,const int16_t *src,unsigned count,unsigned lanes){
 for(unsigned i=0;i<count;i++){
  waveWord(dst,(uint16_t)src[2*i]);
  if(lanes==2)waveWord(dst+2,(uint16_t)src[2*i+1]);
  dst+=2*lanes;
 }
}
