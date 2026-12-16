#include <Carbon.h>
#include <stdio.h>
#include <string.h>
/* Compare the spacing of public entry points in these two specific
   PowerPC builds. Never infer a general API level from this layout. */
int main(void){
 Str255 name,err;Ptr mainp=NULL;ConnectionID c;
 memcpy(name,"\011CarbonLib",10);
 OSErr e=GetSharedLibrary(name,kPowerPCArch,kReferenceCFrag,&c,&mainp,err);
 if(e){printf("CarbonLib connection error %d",e);return 1;}
 const char *names[]={"DragWindow","ResizeWindow","GrowWindow","CreateNewWindow","CreateDataBrowserControl","InstallEventHandler"};
 UInt32 entry[6]={0};
 for(int i=0;i<6;i++){
  Ptr addr=NULL;SymClass type=0;name[0]=strlen(names[i]);memcpy(name+1,names[i],name[0]);
  e=FindSymbol(c,name,&addr,&type);
  if(e||!addr||type!=2){printf("Symbol unavailable: %s\n",names[i]);getchar();return 1;}
  memcpy(&entry[i],addr,sizeof entry[i]);
 }
 LONGINT api=0;Gestalt('cbon',&api);
 printf("Carbon API: %08lx\n",(unsigned long)api);
 for(int i=1;i<6;i++)printf("%s relative to DragWindow: %ld\n",names[i],(long)(entry[i]-entry[0]));
 /* Only these two measured layouts are labeled. Other builds, including
    stock 1.5, are evidence for inspection and never a failed OS install. */
 const UInt32 known[2][5]={{836,1372,11668,657712,251396},{956,1608,12020,658640,252324}};
 const char *label="No reference match. Check the installed file separately.";
 for(int i=0;i<2;i++){
  int match=1;
  for(int j=0;j<5;j++)if(entry[j+1]-entry[0]!=known[i][j])match=0;
  if(match)label=i?"Matches the 1.6.1 test build.":"Matches the 1.6 test build.";
 }
 printf("%s\n",label);
 CloseConnection(&c);
 printf("Press Return to quit.\n");fflush(stdout);getchar();
 return 0;
}
