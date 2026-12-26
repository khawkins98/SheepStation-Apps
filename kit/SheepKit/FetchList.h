#pragma once
#include <string.h>
#include <stdint.h>
enum {FetchMax=32,FetchBytes=16*1024*1024};
typedef struct {char name[32],url[256],hash[65];uint32_t size;} FetchItem;
typedef struct {int line;const char *reason;} FetchProblem;

static const char *parseItem(FetchItem *out,char *s,int depot){
 const char *columns="Separate name, bytes, SHA-256 and URL with tabs.";
 char *n=strchr(s,'\t');if(!n)return columns;*n++=0;
 char *hash=strchr(n,'\t');if(!hash)return columns;*hash++=0;
 char *url=strchr(hash,'\t');if(!url)return columns;*url++=0;
 if(!*s||strlen(s)>31||s[0]=='.'||s[0]==' '||s[strlen(s)-1]==' ')
  return "Use a file name of 1-31 bytes without a leading dot or outer spaces.";
 for(char *p=s;*p;p++)if((unsigned char)*p<32||*p==':'||*p=='/'||*p=='\\')
  return "Use a file name without path separators or control characters.";
 const char *length="Enter a byte count from 1 to 16777216.";
 if(!*n||strlen(n)>8)return length;
 uint32_t size=0;
 for(;*n;n++){if(*n<'0'||*n>'9')return length;size=size*10+(*n-'0');}
 if(!size||size>FetchBytes)return length;
 const char *hex="Use 64 hexadecimal digits for SHA-256.";
 if(strlen(hash)!=64)return hex;
 for(int i=0;i<64;i++){
  if(hash[i]>='A'&&hash[i]<='F')hash[i]+=32;
  if(!strchr("0123456789abcdef",hash[i]))return hex;
 }
 if(!strcmp(url,"depot:package")){
  if(!depot)return "Open a Sheep Depot list with Command-H.";
  size_t len=strlen(s);
  if(len<=4||strcmp(s+len-4,".shp")||size>4*1024*1024+128)
   return "Check the .shp name and Depot package size.";
 }else{
  if(depot)return "Use depot:package for a Sheep Depot entry.";
  int prefix=!strncmp(url,"http://",7)?7:!strncmp(url,"https://",8)?8:0;
  if(!prefix||!url[prefix]||url[prefix]=='/'||url[prefix]==':')
   return "Enter a full HTTP or HTTPS URL with a host.";
  if(strlen(url)>255)return "Shorten the URL to 255 bytes.";
  for(char *p=url+prefix;*p;p++)if((unsigned char)*p<=32||(unsigned char)*p>=127||strchr("@#\\",*p))
   return "Check URL characters. Omit credentials, spaces and fragments.";
 }
 strcpy(out->name,s);out->size=size;strcpy(out->hash,hash);strcpy(out->url,url);return NULL;
}

/* The caller supplies n+1 writable bytes and a separate pending queue.
   Count physical lines, including comments and empty lines, with CRLF as one. */
static int parseList(FetchItem *out,char *text,int n,int depot,FetchProblem *problem){
 text[n]=0;int used=0;
 *problem=(FetchProblem){0,NULL};
 for(char *s=text;s<text+n;){
  problem->line++;
  char *end=s+strcspn(s,"\r\n");
  if(end<text+n&&!*end){problem->reason="Remove the embedded zero byte.";return -1;}
  char *next=end;
  if(*end){next+=(*end=='\r'&&end[1]=='\n')?2:1;*end=0;}
  if(*s&&*s!='#'){
   problem->reason=used>=FetchMax?"Split this list into groups of 32 files.":parseItem(out+used,s,depot);
   if(problem->reason)return -1;
   used++;
  }
  s=next;
 }
 return used;
}
