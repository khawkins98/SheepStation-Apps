/* Private stock 9.2.2 trial. Only the known CarbonLib 1.5 -> 1.6.1
   transition is enabled. AppleScript always uses Apple's installer. */
#include "LabKit.h"
#include "Platinum.h"
#include "Digest.h"
#include "Forks.h"
#include "CarbonPlan.h"
#include <stdio.h>

enum { Check=1, Update, Restore, Script, BadHash=-31700 };
static Folder ext, media, root;
static char status[180], summary[150];
static int carbon, script, mounting;
static unsigned long mountStarted,lastScan;
static const char *pins[][2]={
 {"2570d44479c03a7fc4afe6bd91e6848e565358b7901b5a1cea74c71b986e6695",
  "c6a39db1045d7385bb6813cd38ada4857fc2a8eca71c832fcdd85e4e6bf17374"},
 {"9e5cc11a051dfd46c00332c475700ecba94843d874d387ed56f1cdb3d41ee237",
  "833641adea5de23310b1342ee099dbc263a67e81a96d445c107ff144adf36e09"},
 {"8c644fe7335046ef128c1eb136a4d6249f52fcf5226badbd3f9ccb8cb4a3937d",
  "eb32906793473db72c052bb1eaa796798302af0acdcda66fe158d49cea7f55c3"},
 /* The mounted application is a separate file from the self-mounting image. */
 {"9458fa03c476e0b57d1347fb81df313e69573ec86c26a099ed284bd4324c3ebc",
  "3a4b96c17e7d9370b6a52b96efb27103ac95b53a2f3b43fb295ae07df0a39f40"}
};
static FSSpec child(Folder parent,const char *name){
 FSSpec file={0};file.vRefNum=parent.vol;file.parID=parent.id;
 file.name[0]=strlen(name);memcpy(file.name+1,name,file.name[0]);return file;
}
static int version(FSSpec file){
 short old=CurResFile(),ref=FSpOpenResFile(&file,fsRdPerm);
 if(ref<0)return -1;
 Handle h=Get1Resource('vers',1);
 int v=-1;
 if(h&&GetHandleSize(h)>=4){
  unsigned char *p=(unsigned char*)*h;
  if(p[2]==0x80)v=p[0]*256+p[1];
 }
 CloseResFile(ref);UseResFile(old);return v;
}
static OSErr folder(const char *name,int create,Folder *out){
 FSSpec file=child(root,name);CInfoPBRec pb;
 OSErr e=fileInfo(&file,&pb);LONGINT id=0;
 if(e==fnfErr&&create)e=FSpDirCreate(&file,smSystemScript,&id);
 else if(!e){
  if(!is_directory(&pb))return dupFNErr;
  id=pb.dirInfo.ioDrDirID;
 }
 if(!e)*out=(Folder){root.vol,id};
 return e;
}
static OSErr transfer(FSSpec src,FSSpec *dest,int index){
 static unsigned char buf[32768];
 FInfo info;OSErr e=FSpGetFInfo(&src,&info);
 if(e)return e;
 if(index==1||index==3){
  if(info.fdType!='APPL'||info.fdCreator!=(index==1?'oneb':'chsk'))return paramErr;
 }else if(info.fdType!='INIT'||info.fdCreator!='cbon')return paramErr;
 for(int rf=0;rf<=1&&!e;rf++){
  short input=0,output=0;LONGINT left=0;Digest d;digestInit(&d);
  e=openFork(&src,rf,fsRdPerm,&input);
  if(!e)e=GetEOF(input,&left);
  if(!e&&(left<=0||left>4194304))e=paramErr;
  if(!e&&dest)e=openFork(dest,rf,fsWrPerm,&output);
  while(!e&&left>0){
   LONGINT n=left>32768?32768:left;
   e=readExact(input,buf,n);
   if(!e)digestAdd(&d,buf,n);
   if(!e&&dest)e=writeExact(output,buf,n);
   left-=n;
  }
  e=closeRef(&input,e);e=closeRef(&output,e);
  unsigned char bytes[32];char hex[65];
  digestEnd(&d,bytes);digestHex(hex,bytes);
  if(!e&&strcmp(hex,pins[index][rf]))e=BadHash;
 }
 return e;
}
static OSErr move(Folder from,Folder to){
 CMovePBRec m={0};Str255 name;LabPString(name,"CarbonLib");
 if(from.vol!=to.vol)return paramErr;
 m.ioVRefNum=from.vol;m.ioDirID=from.id;m.ioNamePtr=name;m.ioNewDirID=to.id;
 return PBCatMoveSync(&m);
}
static CarbonFile identify(Folder where){
 FSSpec file=child(where,"CarbonLib");
 CInfoPBRec pb;
 OSErr e=fileInfo(&file,&pb);
 if(e==fnfErr)return MissingFile;
 if(e||is_directory(&pb))return OtherFile;
 int v=version(file);
 if(v==0x150&&!transfer(file,NULL,2))return StockFile;
 if(v==0x161&&!transfer(file,NULL,0))return UpdateFile;
 return OtherFile;
}
static CarbonFile retained(const char *name){
 Folder dir;
 OSErr e=folder(name,0,&dir);
 if(e==fnfErr)return MissingFile;
 return e?OtherFile:identify(dir);
}
static CarbonPlan inspectCarbon(void){
 return planCarbon(identify(ext),retained("Sheep Carbon Backup"),retained("Sheep Carbon Stage"));
}
static OSErr switchCarbon(int undo, CarbonPlan plan){
 if(undo){
  if(plan!=Installed&&plan!=Recover)return paramErr;
 }else if(plan!=Ready&&plan!=Staged)return paramErr;
 /* Check the media before creating any backup or staging directories. */
 if(plan==Ready&&identify(media)!=UpdateFile)return BadHash;
 Folder saved,stage;
 OSErr e=folder("Sheep Carbon Backup",!undo,&saved);
 if(!e&&plan==Recover)return move(saved,ext);
 if(!e)e=folder("Sheep Carbon Stage",!undo,&stage);
 if(e)return e;
 FSSpec old=child(saved,"CarbonLib"),next=child(stage,"CarbonLib");
 FSSpec active=child(ext,"CarbonLib"),src=child(media,"CarbonLib");
 CInfoPBRec pb;
 if(undo){
  if(version(old)!=0x150)return paramErr;
  e=transfer(old,NULL,2);if(e)return e;

  if(version(active)!=0x161)return paramErr;
  e=transfer(active,NULL,0);if(e)return e;
  if(fileInfo(&next,&pb)!=fnfErr)return dupFNErr;
  e=move(ext,stage);if(e)return e;
  e=move(saved,ext);
  if(e&&move(stage,ext))return ioErr;
  return e;
 }
 if(version(active)!=0x150||fileInfo(&old,&pb)!=fnfErr)return paramErr;
 e=transfer(active,NULL,2);if(e)return e;
 e=fileInfo(&next,&pb);
 if(e==fnfErr){
  e=fileInfo(&src,&pb);if(e)return e;
  e=FSpCreate(&next,'cbon','INIT',smSystemScript);if(e)return e;
  e=transfer(src,&next,0);
  if(!e)e=copy_finder_info(&pb,&next);
  if(e){FSpDelete(&next);return e;}
 }else if(e)return e;
 /* Only move the original after rereading the completed staged forks.
    A stopped trial between the two moves can restore the retained file. */
 e=transfer(next,NULL,0);if(e)return e;
 if(version(next)!=0x161)return paramErr;
 e=move(ext,saved);if(e)return e;
 e=move(stage,ext);
 if(e&&move(saved,ext))return ioErr;
 return e;
}
static CarbonPlan refresh(void){
 CarbonPlan plan=inspectCarbon();
 carbon=version(child(ext,"CarbonLib"));script=version(child(ext,"AppleScript"));
 snprintf(summary,sizeof summary,"CarbonLib   %s                         AppleScript   %s",
   carbon==0x150?"1.5":carbon==0x161?"1.6.1":"Other or missing",
   script==0x160?"1.6":script==0x183?"1.8.3":"Other or missing");
 LabEnable(Check,!mounting);
 LabEnable(Update,!mounting&&(plan==Ready||plan==Staged));
 LabEnable(Restore,!mounting&&(plan==Installed||plan==Recover));
 LabEnable(Script,!mounting&&script==0x160&&plan!=Recover&&plan!=Blocked);
 LabRefresh();
 return plan;
}
/* A same-named volume is never enough to authorize a launch. Observe the
   transition from absent to one locked volume after opening the pinned SMI.
   Verify the application on that volume separately before passing control. */
static OSErr findImage(short *result){
 static const char name[]="AppleScript Install";
 *result=0;
 for(int index=1;index<=64;index++){
  HParamBlockRec pb={0};Str255 volume;
  pb.volumeParam.ioNamePtr=volume;pb.volumeParam.ioVolIndex=index;
  OSErr e=PBHGetVInfoSync(&pb);
  if(e==nsvErr)return noErr;
  if(e)return e;
  if(volume[0]!=sizeof(name)-1||memcmp(volume+1,name,sizeof(name)-1))continue;
  if(*result||!(pb.volumeParam.ioVAtrb&0x80))return paramErr;
  *result=pb.volumeParam.ioVRefNum;
 }
 return paramErr;
}
static OSErr launchVerified(FSSpec file,int index){
 OSErr e=transfer(file,NULL,index);
 if(e)return e;
 LaunchParamBlockRec block={0};block.launchBlockID=extendedBlock;
 block.launchEPBLength=extendedBlockLen;block.launchControlFlags=launchContinue;
 block.launchAppSpec=&file;return LaunchApplication(&block);
}
static unsigned idle(void){
 if(!mounting)return 30;
 unsigned long now=TickCount();
 if(now-mountStarted>=900){
  mounting=0;
  strcpy(status,"Mount timed out. Eject AppleScript Install if present before retrying.");
  refresh();return 30;
 }
 if(now-lastScan<12)return 12;
 lastScan=now;
 short vol=0;
 OSErr e=findImage(&vol);
 if(!e&&!vol)return 12;
 mounting=0;
 CarbonPlan plan=refresh();
 if(!e&&script==0x160&&plan!=Blocked&&plan!=Recover){
  e=launchVerified(child((Folder){vol,2},"Apple SW Install"),3);
  if(!e)strcpy(status,"Review the destination and license in Apple SW Install.");
  else if(e==BadHash)strcpy(status,"Installer verification failed. Eject AppleScript Install and check the source.");
  else snprintf(status,sizeof status,"Could not open Apple SW Install (%d). Eject the image before retrying.",e);
 }else strcpy(status,"Disk or system changed. Check the Mac and eject AppleScript Install.");
 LabRefresh();return 30;
}
static void command(int id){
 if(mounting)return;
 CarbonPlan plan=refresh();
 OSErr e=0;
 if(plan==Blocked){
  strcpy(status,"Unknown or conflicting CarbonLib files. Inspect the disk or use your clone.");
  return;
 }
 if(plan==Recover&&id!=Restore){
  strcpy(status,"CarbonLib is missing. Choose Restore before restarting this Mac.");
  return;
 }
 if(id==Check){
  const char *description=plan==Ready?"Stock CarbonLib verified. Ready to update.":
    plan==Staged?"Original verified. The staged update can be reused.":
    plan==Installed?"Updated CarbonLib and original backup verified.":
    "Updated CarbonLib verified. No original backup found.";
  strcpy(status,description);
 }
 if(id==Update||id==Restore){
  e=switchCarbon(id==Restore,plan);
  plan=refresh();
  if(!e&&(id==Update?plan!=Installed:(plan!=Staged&&plan!=Ready)))e=BadHash;
  if(!e)strcpy(status,id==Update?"CarbonLib backed up and updated. Restart required.":"Previous CarbonLib restored. Restart required.");
 }
 if(id==Script&&script==0x160){
  short vol=0;
  e=findImage(&vol);
  if(e||vol){
   strcpy(status,"Check mounted disks. Eject any AppleScript Install image first.");
  }else{
   e=launchVerified(child(media,"AppleScript 1.8.3.smi"),1);
   if(!e){
    mounting=1;mountStarted=lastScan=TickCount();
    strcpy(status,"Waiting for AppleScript Install. The original installer will open.");
    refresh();
   }else if(e==BadHash)strcpy(status,"AppleScript image verification failed. Check the source disc.");
   else snprintf(status,sizeof status,"Could not open the AppleScript image (%d). Check the source disc.",e);
  }
  LabRefresh();return;
 }
 if(plan==Recover)strcpy(status,"CarbonLib is missing. Choose Restore before restarting this Mac.");
 else if(e==BadHash)strcpy(status,"Fork verification failed. Check the media and backup before restarting.");
 else if(e)snprintf(status,sizeof status,"Stopped (%d). Check the extension and the backup before restarting.",e);
 LabRefresh();
}
static void draw(void){
 boxFill(0,0,622,290,LabSurface());font(18,bold,LabText());
 label(20,33,"System Profile");font(12,0,LabText());
 label(20,60,"Mac OS 9.2.2     /     Private installation trial");
 label(20,92,summary);
 label(20,123,"Update replaces CarbonLib 1.5 with 1.6.1 and keeps the original in the System Folder.");
 label(20,145,"Open Installer starts AppleScript 1.8.3 setup. Review the destination and license.");
 label(20,167,"Restore affects CarbonLib only. Restart after any change and verify with RuntimeLab.");
 clipped(20,255,585,status);
}
int main(void){
 static const LabItem menu[]={{"Check",'K',Check},{"Update CarbonLib",'U',Update},
 {"Restore CarbonLib",'R',Restore},{"Open Installer",'O',Script},{"Quit",'Q',LabQuit},{NULL,0,0}};
 LONGINT system=0;
 if(Gestalt('sysv',&system)||system!=0x922||appFolder(&media)||
    FindFolder(-32768,'extn',false,&ext.vol,&ext.id)||
    FindFolder(-32768,'macs',false,&root.vol,&root.id)||root.vol!=ext.vol)return 1;
 if(!LabBegin("System Profile",622,290,menu))return 1;
 LabButton(Check,"Check",20,193,85);LabButton(Update,"Update CarbonLib",115,193,158);
 LabButton(Restore,"Restore CarbonLib",283,193,153);LabButton(Script,"Open Installer",446,193,156);
 command(Check);LabRun((LabActions){draw,command,NULL,NULL,idle});return 0;
}
