#include "LabKit.h"
#include "Family.h"
#include "Parcel.h"
#include "Destination.h"
#include <stdlib.h>
enum { From=1,To,Pack,Verify,Restore,Stop,Refresh,Max=512,Page=11 };
typedef struct {char name[32];uint32_t d,r;int archive;} Row;
static short W=680,H=414;
static Row rows[Max];
static int count,top,sel,partial;
static Folder input;
static RestoreTarget target;
static char here[256],there[256],message[160],hex[65],detail[100];
static Parcel job;
static void locate(Folder dir,char *s){
 CInfoPBRec pb;Str255 n;
 if(catalog(dir.vol,dir.id,n,-1,&pb)){strcpy(s,"Unavailable");return;}
 memcpy(s,n+1,n[0]);s[n[0]]=0;
}
static Folder nearby(Folder base,const char *name){
 CInfoPBRec pb;Str255 n;LabPString(n,name);
 if(!catalog(base.vol,base.id,n,0,&pb)&&is_directory(&pb))base.id=pb.dirInfo.ioDrDirID;
 return base;
}
static int byName(const void *p,const void *q){return strcmp(((Row*)p)->name,((Row*)q)->name);}
static void position(void){
 if(sel<top)top=sel;
 if(sel>=top+Page)top=sel-Page+1;
}
static void scan(StringPtr keep){
 locate(input,here);count=sel=top=partial=0;
 for(int i=1;i<=Max+1;i++){
  Str255 n;CInfoPBRec pb;OSErr e=catalog(input.vol,input.id,n,i,&pb);
  if(e){if(e!=fnfErr)partial=1;break;}
  if(i>Max){partial=1;break;}
  if(is_directory(&pb))continue;
  if(!validLeaf(n)){partial=1;continue;}
  Row *v=&rows[count++];memcpy(v->name,n+1,n[0]);v->name[n[0]]=0;
  v->d=pb.hFileInfo.ioFlLgLen;v->r=pb.hFileInfo.ioFlRLgLen;
  v->archive=pb.hFileInfo.ioFlFndrInfo.fdType=='Shp1'||(n[0]>=4&&!memcmp(n+n[0]-3,".shp",4));
 }
 qsort(rows,count,sizeof(Row),byName);
 if(keep)for(int j=0;j<count;j++)if(keep[0]==strlen(rows[j].name)&&!memcmp(keep+1,rows[j].name,keep[0]))sel=j;
 position();
}
static void controls(void){
 int ar=count&&rows[sel].archive;
 LabEnable(From,!job.active);LabEnable(To,!job.active);LabEnable(Stop,job.active);
 LabEnable(Pack,!job.active&&count&&!ar);LabEnable(Verify,!job.active&&ar);LabEnable(Restore,!job.active&&ar);
 LabRefresh();
}
static void drawPage(void){
 unsigned long fg=LabText();char text[120];
 boxFill(0,0,W,H,LabSurface());familyBar(W,151,"SheepArchive","Fork inspector");
 font(10,bold,fg);label(15,61,"Files in");clipped(63,61,195,here);
 label(340,61,"Restore to");clipped(408,61,W-423,there);
 boxFill(14,75,316,246,paper);boxFill(14,75,316,25,FamilyNight);
 font(10,bold,paper);sprintf(text,"%d file%s%s",count,count==1?"":"s",partial?"  (partial)":"");label(22,92,text);label(249,92,"Format");
 for(int i=top;i<count&&i<top+Page;i++){
  Row *v=rows+i;int y=100+20*(i-top);
  boxFill(14,y,316,20,i==sel?FamilySky:i%2?FamilyMist:paper);
  font(10,0,i==sel?paper:ink);clipped(23,y+14,214,v->name);label(249,y+14,v->archive?"Archive":"Original");
 }
 boxFill(340,75,W-354,246,FamilyMist);
 font(12,bold,ink);if(count)clipped(355,102,W-385,rows[sel].name);else label(355,102,"Choose a folder with files");
 uint32_t d=count?rows[sel].d:0,r=count?rows[sel].r:0;
 /* An unopened .shp has its own data fork. Only show the contents
    after a successful operation on the current selection. */
 if(hex[0]){d=job.size[0];r=job.size[1];}
 font(10,0,muted);label(355,130,hex[0]?"Archive contents, logical bytes":"Selected file, logical bytes");
 meter(355,141,W-385,15,d,r);font(12,bold,sea);label(355,181,"Data");number(W-30,181,d);
 font(12,bold,grape);label(355,204,"Resource");number(W-30,204,r);
 boxFill(355,221,W-385,1,0xb4c1cc);font(10,bold,ink);label(355,245,"SHA-256  /  header and both forks");
 TextFont(4);TextSize(10);TextFace(0);
 if(hex[0]){MoveTo(355,268);DrawText(hex,0,32);label(355,284,hex+32);}
 else label(355,268,"Verify an archive to see its digest.");
 font(10,0,muted);clipped(355,306,W-380,detail);
 font(12,bold,fg);clipped(15,347,W-30,message);
 if(job.active){
  unsigned long total=job.size[0]+job.size[1];meter(15,360,W-30,12,job.done,total-job.done);
 }else{font(10,0,fg);label(15,371,"Pack saves beside the original. Restore asks for a folder. Use Target to change it.");}
 familyFooter(W,H,"Use trusted archives. A digest checks integrity, not authorship.",hex[0]?FamilySage:FamilySky);

}
static void clearTarget(void){
 target.folder.id=0;
 strcpy(there,"Choose on first restore");
}
static void writeError(OSErr e,int packing){
 if(e==PackageFolder)strcpy(message,packing?"Copy the original outside the installed app folder before packing.":"Select a target outside the installed app folder.");
 else if(e==wPrErr||e==vLckdErr||e==permErr||e==wrPermErr)
  strcpy(message,packing?"Cannot write here. Copy the original to a writable folder first.":"Cannot write there. Choose a writable target folder.");
 else if(e==dskFulErr)strcpy(message,"Disk full. Free space or choose another folder.");
 else if(e==ChangedFolder)strcpy(message,"Target moved or changed. Choose it again.");
 else if(e==volOffLinErr||e==nsvErr||e==dirNFErr||e==offLinErr)
  strcpy(message,"Folder unavailable. Reconnect the disk and choose the folder again.");
 else sprintf(message,"File operation failed (%d). No output published.",e);
}
static int chooseTarget(void){
 Folder folder;
 OSErr e=chooseFolder(&folder,"Restore into a writable folder");
 if(e==userCanceledErr){strcpy(message,"Canceled. Target unchanged.");return 0;}
 RestoreTarget next={0};
 if(!e)e=inspectDestination(folder,&next);
 if(e){clearTarget();writeError(e,0);return 0;}
 target=next;
 memcpy(there,target.name+1,target.name[0]);there[target.name[0]]=0;
 strcpy(message,"New restore target selected.");
 return 1;
}
static void complete(OSErr e){
 hex[0]=detail[0]=0;
 if(job.cleanup)sprintf(message,"Cleanup error %d. Check for a temporary file.",job.cleanup);
 else if(e==BadDigest)strcpy(message,"Checksum mismatch. Nothing restored.");
 else if(e==BadParcel||e==eofErr)strcpy(message,"Invalid name, size or archive header. No output.");
 else if(e==dupFNErr)strcpy(message,"Name already in use. Existing file preserved.");
 else if(e==userCanceledErr)strcpy(message,"Stopped. No output published.");
 else if(e==SourceChanged)strcpy(message,"Source changed. Refresh and retry. No output published.");
 else if(e)writeError(e,job.mode==PackOne);
 else{
  strcpy(message,job.mode==PackOne?"Packed both forks. Choose Verify to read the archive back.":job.mode==CheckOne?"Verified. The stored SHA-256 matches.":"Restored both forks. The stored SHA-256 matches.");
  digestHex(hex,job.hash);sprintf(detail,"%lu data + %lu resource bytes",(unsigned long)job.size[0],(unsigned long)job.size[1]);
 }
 scan(!e&&job.mode==PackOne?job.target.name:job.source.name);controls();
}
static unsigned idle(void){
 if(!job.active)return 30;
 OSErr e=parcelStep(&job);
 if(!job.active){complete(e);return 30;}
 sprintf(message,"%s   /   %lu KiB processed",job.mode==PackOne?"Packing":job.mode==CheckOne?"Checking":"Restoring",(unsigned long)job.done/1024);
 LabInvalidate(13,326,W-26,50);return 1;
}
static void action(int id){
 if(job.active){if(id==Stop)complete(parcelEnd(&job,userCanceledErr));return;}
 if(id==Stop)return;
 if(id==To){chooseTarget();controls();return;}
 if(id==From||id==Refresh){
  OSErr e=0;
  if(id==From)e=chooseFolder(&input,"Choose source folder");
  if(e)strcpy(message,"Folder unchanged.");
  else{hex[0]=detail[0]=message[0]=0;scan(NULL);}
  controls();return;
 }
 if(!count||((id==Pack)==rows[sel].archive)){strcpy(message,"Choose an original to pack or a .shp to verify or restore.");LabRefresh();return;}
 if(id==Restore){
  if(!target.folder.id){
   if(!chooseTarget()){controls();return;}
  }else{
   OSErr e=checkDestination(&target);
   if(e){clearTarget();writeError(e,0);controls();return;}
  }
 }else if(id==Pack){
  RestoreTarget location;
  OSErr e=inspectDestination(input,&location);
  if(e){writeError(e,1);controls();return;}
 }
 hex[0]=detail[0]=message[0]=0;
 FSSpec src={0};src.vRefNum=input.vol;src.parID=input.id;
 src.name[0]=strlen(rows[sel].name);memcpy(src.name+1,rows[sel].name,src.name[0]);
 OSErr e=parcelStart(&job,id==Pack?PackOne:id==Verify?CheckOne:ExtractOne,src,id==Restore?target.folder:input,1);
 if(e)complete(e);else controls();
}
static void key(int c){
 if(c==27){action(Stop);return;}
 if(job.active||!count)return;
 if(c==30&&sel)sel--;
 else if(c==31&&sel+1<count)sel++;
 else return;
 hex[0]=detail[0]=message[0]=0;position();controls();
}
static void click(Point pt){
 if(job.active||pt.h<14||pt.h>=330||pt.v<100||pt.v>=320)return;
 int i=top+(pt.v-100)/20;
 if(i<count){sel=i;hex[0]=detail[0]=message[0]=0;controls();}
}
int main(void){
 static const LabItem menu[]={{"Source Folder...",'O',From},{"Destination...",'D',To},{"Pack",'P',Pack},{"Verify",'V',Verify},{"Restore",'R',Restore},{"Stop",'.',Stop},{"Refresh",'U',Refresh},{"Quit",'Q',LabQuit},{NULL,0,0}};
 if(!LabBeginSized("SheepArchive",&W,&H,624,408,menu))return 1;
 Folder base;if(appFolder(&base))return 1;
 input=nearby(base,"Inbox");clearTarget();
 const char *names[]={"Source...","Target...","Pack","Verify","Restore","Stop"};
 int stride=(W-158)/6;
 for(int i=0;i<6;i++)if(!LabButton(i+1,names[i],151+stride*i,12,stride-5))return 1;
 scan(NULL);controls();strcpy(message,"Choose an original to pack or a .shp archive to verify.");
 LabRun((LabActions){drawPage,action,click,key,idle});
 if(job.active)parcelEnd(&job,userCanceledErr);
 return 0;
}
