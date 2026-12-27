#include "LabKit.h"
#include "LabSave.h"
#include "Platinum.h"
#include <stdio.h>
#include <string.h>
/* Inside Macintosh, Interapplication Communication ch.10. Multiversal omits
   these declarations; AppleScriptLib supplies the classic CFM entry points. */
extern pascal ComponentInstance OpenDefaultComponent(OSType, OSType);
extern pascal OSErr CloseComponent(ComponentInstance);
extern pascal long OSALoad(ComponentInstance, const AEDesc *, long, long *);
extern pascal long OSAExecute(ComponentInstance, long, long, long, long *);
extern pascal long OSADisplay(ComponentInstance, long, DescType, long,
                              AEDesc *);
extern pascal long OSADispose(ComponentInstance, long);
extern pascal long OSACompile(ComponentInstance, const AEDesc *, long, long *);
extern pascal long OSAStore(ComponentInstance, long, DescType, long, AEDesc *);
extern pascal long OSASetActiveProc(ComponentInstance, UniversalProcPtr, long);
extern pascal long OSAScriptError(ComponentInstance, OSType, DescType,
                                  AEDesc *);
static char result[256];
#include "URLClient.h"
static char rows[19][110];
static int n;
static void version(OSType folder,const char *name){
 Str255 p;short vol;LONGINT dir;
 LabPString(p,name);
 short old=CurResFile();
 short e=FindFolder(-32768,folder,false,&vol,&dir);
 short file=e?-1:HOpenResFile(vol,dir,p,fsRdPerm);
 if(file==-1){snprintf(rows[n++],110,"%s   unavailable (%d)",name,e?e:ResError());return;}
 Handle h=Get1Resource('vers',1);
 if(h && GetHandleSize(h)>=7 && (unsigned char)(*h)[6]<=GetHandleSize(h)-7){
  unsigned char *v=(unsigned char*)*h;
  snprintf(rows[n++],110,"%s    %.*s    [%02x%02x %02x%02x]",name,(int)v[6],(char*)v+7,v[0],v[1],v[2],v[3]);
 }else snprintf(rows[n++],110,"%s    no version",name);
 CloseResFile(file);UseResFile(old);
}
static void carbon(void){
 Str255 name,err;Ptr mainp=NULL;ConnectionID c;
 LabPString(name,"CarbonLib");
 short e=GetSharedLibrary(name,kPowerPCArch,kReferenceCFrag,&c,&mainp,err);
 if(e){
  snprintf(rows[n++],110,"Classic CarbonLib connection error %d. Use Identity for a Carbon client.",e);
  return;
 }
 const char *names[]={"FSGetCatalogInfo","FSOpenIterator","FSGetCatalogInfoBulk","CreateDataBrowserControl","CreateNewWindow","InstallEventHandler","HIViewFindByID"};
 for(unsigned i=0;i<sizeof names/sizeof names[0];i++){
  Ptr addr=NULL;SymClass type=0;LabPString(name,names[i]);
  int ok=!FindSymbol(c,name,&addr,&type)&&addr;
  snprintf(rows[n++],110,"CarbonLib    %s    %s",names[i],ok?"present":"missing");
 }
 CloseConnection(&c);
}
static void draw(void){
 boxFill(0,0,598,484,LabSurface());font(18,bold,LabText());label(20,32,"Runtime Lab   /   PowerPC");
 font(12,0,LabText());
 for(int i=0;i<n;i++)clipped(20,62+i*22,555,rows[i]);
 clipped(20,458,555,result);
}
static void check(void){
 version('extn',"CarbonLib");version('extn',"AppleScript");version('extn',"URL Access");
 version('extn',"Open Transport");version('ctrl',"Software Update");version('extn',"Navigation Services");
 carbon();
 URLClient u={0};int ok=bindClient(&u);
 snprintf(rows[n++],110,"SheepFetch    URLAccessLib    %s",ok?"all required symbols found":"unavailable");
 if(ok)CloseConnection(&u.connection);
 const char script[]="return \"AppleScript OSA   /   \" & (version as string) & \"   /   6 x 7 = \" & (6 * 7 as string)";
 ComponentInstance c=OpenDefaultComponent('osa ','ascr');
 AEDesc src={typeNull,NULL},text={typeNull,NULL};long id=0,val=0;
 long e=c?AECreateDesc(typeChar,script,strlen(script),&src):paramErr;
 if(!e)e=OSACompile(c,&src,0,&id);
 if(!e)e=OSAExecute(c,id,0,0,&val);
 if(!e)e=OSADisplay(c,val,typeChar,0,&text);
 if(e)snprintf(result,sizeof result,"OSA error %ld",e);
 if(e==-2700)OSAScriptError(c,'errs',typeChar,&text);
 if(text.dataHandle){
  long n=GetHandleSize(text.dataHandle);
  if(n>0&&n<256){memcpy(result,*text.dataHandle,n);result[n]=0;}
  for(char *p=result;*p;p++)if(*p=='\t')*p=' ';
  AEDisposeDesc(&text);
 }
 if(src.dataHandle)AEDisposeDesc(&src);
 if(val)OSADispose(c,val);
 if(id)OSADispose(c,id);
 if(c)CloseComponent(c);
}
static void nop(int id){(void)id;}
int main(void){
 static const LabItem menu[]={{"Quit",'Q',LabQuit},{NULL,0,0}};
 if(!LabBegin("Runtime Lab",598,484,menu))return 1;
 check();LabRun((LabActions){draw,nop,NULL,NULL,NULL});return 0;
}
