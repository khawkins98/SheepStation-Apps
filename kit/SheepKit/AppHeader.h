#pragma once
#include "Parcel.h"

static int appHeader(const unsigned char *h){
 if(memcmp(h,"SHEEP001",8)||!validLeaf(h+8)||h[8]>22||memcmp(h+40,"APPL",4)||!read32(h+68))return 0;
 for(unsigned i=9;i<9u+h[8];++i){
  unsigned c=h[i];
  if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c==' '))return 0;
 }
 return h[9]!=' '&&h[8+h[8]]!=' '&&!(read32(h+48)&0xc000);
}
