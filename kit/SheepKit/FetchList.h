#pragma once
#include <string.h>
#include <stdint.h>
enum {FetchMax=32,FetchBytes=16*1024*1024};
typedef struct {char name[32],url[256],hash[65];uint32_t size;} FetchItem;
static int parseItem(FetchItem *out,char *s){
 char *n=strchr(s,'\t');if(!n)return 0;*n++=0;
 char *hash=strchr(n,'\t');if(!hash)return 0;*hash++=0;
 char *url=strchr(hash,'\t');if(!url)return 0;*url++=0;
 if(!*s||strlen(s)>31||s[0]=='.'||s[0]==' '||s[strlen(s)-1]==' ')return 0;
 for(char *p=s;*p;p++)if((unsigned char)*p<32||*p==':'||*p=='/'||*p=='\\')return 0;
 if(!*n||strlen(n)>8||strlen(hash)!=64||strlen(url)>255)return 0;
 uint32_t size=0;
 for(;*n;n++){if(*n<'0'||*n>'9')return 0;size=size*10+(*n-'0');}
 if(!size||size>FetchBytes)return 0;
 for(int i=0;i<64;i++){
  if(hash[i]>='A'&&hash[i]<='F')hash[i]+=32;
  if(!strchr("0123456789abcdef",hash[i]))return 0;
 }
 if(!strcmp(url,"depot:package")){
  size_t len=strlen(s);
  if(len<=4||strcmp(s+len-4,".shp")||size>4*1024*1024+128)return 0;
  strcpy(out->name,s);out->size=size;strcpy(out->hash,hash);strcpy(out->url,url);return 1;
 }
 int prefix=!strncmp(url,"http://",7)?7:!strncmp(url,"https://",8)?8:0;
 if(!prefix||!url[prefix]||url[prefix]=='/'||url[prefix]==':')return 0;
 for(char *p=url+prefix;*p;p++)if((unsigned char)*p<=32||(unsigned char)*p>=127||strchr("@#\\",*p))return 0;
 strcpy(out->name,s);out->size=size;strcpy(out->hash,hash);strcpy(out->url,url);return 1;
}
static int parseList(FetchItem *out,char *text,int n){
 if(memchr(text,0,n))return -1;
 text[n]=0;int used=0;
 for(char *s=text;*s;){
  char *end=s+strcspn(s,"\r\n");
  char *next=*end?end+1:end;*end=0;
  if(*s&&*s!='#'){
   if(used>=FetchMax||!parseItem(out+used,s))return -1;
   used++;
  }
  s=next;
 }
 return used;
}
