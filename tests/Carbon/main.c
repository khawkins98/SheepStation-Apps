#include <Carbon.h>
#include <stdio.h>
#include <string.h>
/* FSRef is opaque. This executable is only for the 32-bit PPC ABI. */
typedef struct {UInt32 opaque[20];} ProbeRef;
extern pascal OSErr FSpMakeFSRef(const FSSpec*,ProbeRef*);
extern pascal LONGINT FSOpenIterator(const ProbeRef*,UInt32,void**);
extern pascal LONGINT FSCloseIterator(void*);
extern pascal LONGINT FSGetCatalogInfoBulk(void*,UInt32,UInt32*,Boolean*,UInt32,void*,ProbeRef*,FSSpec*,void*);
#ifdef CLASSIC
#include "LabKit.h"
#include "Platinum.h"
static char report[10][100];static int lines;
#define printf(...) snprintf(report[lines++],100,__VA_ARGS__)
static void probePaint(void){
 boxFill(0,0,550,238,LabSurface());font(14,0,LabText());
 for(int i=0;i<lines;i++){
  report[i][strcspn(report[i],"\n")]=0;
  label(20,32+i*30,report[i]);
 }
}
static void noop(int id){(void)id;}
#endif
int main(void){
#ifdef CLASSIC
 static const LabItem menu[]={{"Quit",'Q',LabQuit},{NULL,0,0}};
 if(!LabBegin("Catalog Probe",550,238,menu))return 1;
 printf("CatalogProbe / Classic InterfaceLib\n");
#else
 printf("CarbonProbe / Carbon-linked PowerPC\n");
#endif
 short vol; LONGINT dir; FSSpec f; ProbeRef r;void *iter=NULL;
 OSErr e=FindFolder(-32768,'extn',false,&vol,&dir);
 Str255 empty={0};
 if(!e)e=FSMakeFSSpec(vol,dir,empty,&f);
 printf("Extensions folder: %d\n",e);
 if(!e)e=FSpMakeFSRef(&f,&r);
 printf("FSRef: %d\n",e);
 if(!e)e=FSOpenIterator(&r,0,&iter);
 printf("Flat iterator: %d\n",e);
 if(!e){
  UInt32 count=0,total=0; FSSpec files[16];Boolean changed=false;
  do{
   count=0;e=FSGetCatalogInfoBulk(iter,16,&count,&changed,0,NULL,NULL,files,NULL);
   total+=count;
  }while(!e && count && total<4096 && !changed);
  printf("Bulk entries: %lu, end status %d, changed %d\n",(unsigned long)total,e,changed);
  FSCloseIterator(iter);
 }
#ifdef CLASSIC
 if(!e || e==-1417){
  CInfoPBRec pb;Str255 leaf;int rows=0;
  do{
   memset(&pb,0,sizeof pb);
   pb.hFileInfo.ioNamePtr=leaf;pb.hFileInfo.ioVRefNum=vol;
   pb.hFileInfo.ioDirID=dir;pb.hFileInfo.ioFDirIndex=rows+1;
   e=PBGetCatInfoSync(&pb);if(!e)rows++;
  }while(!e && rows<4096);
  printf("Classic one at a time: %d entries, end %d\n",rows,e);
 }
#else
 Str255 name,err;Ptr mainp=NULL;ConnectionID c;
 memcpy(name,"\011CarbonLib",10);
 e=GetSharedLibrary(name,kPowerPCArch,kReferenceCFrag,&c,&mainp,err);
 if(e){printf("CarbonLib connection error %d",e);return 1;}
 const char *names[]={"FSGetCatalogInfo","FSOpenIterator","FSGetCatalogInfoBulk","CreateDataBrowserControl","CreateNewWindow","InstallEventHandler","HIViewFindByID"};
 for(unsigned i=0;i<sizeof names/sizeof names[0];i++){
  Ptr addr=NULL;SymClass type=0;name[0]=strlen(names[i]);memcpy(name+1,names[i],name[0]);
  int ok=!FindSymbol(c,name,&addr,&type)&&addr;
  printf("CarbonLib    %s    %s\n",names[i],ok?"present":"missing");
 }
 CloseConnection(&c);
#endif
#ifdef CLASSIC
 LabRun((LabActions){probePaint,noop,NULL,NULL,NULL});
#else
 printf("Press Return to quit.\n");fflush(stdout);getchar();
#endif
 return 0;
}
