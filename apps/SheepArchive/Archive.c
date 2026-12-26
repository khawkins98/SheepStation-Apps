#include "LabKit.h"
#include "Family.h"
#include "Selection.h"
#define PARCEL_PREVIEW
#include "Parcel.h"
#include "Destination.h"
#include <stdlib.h>
enum { From=1,To,Pack,Verify,Restore,Stop,Refresh,Scroll,Max=512,Page=11,Pitch=19,ListY=122 };
typedef struct {char name[32];uint32_t d,r,type,creator;unsigned short flags;int archive;} Row;
static short W=640,H=414;
static Row rows[Max];
static int count,top,sel,partial;
static Folder input;
static RestoreTarget target;
static char here[256],there[256],message[160],hex[65];
static Parcel job;
enum { PackTree=100,InspectTree,RestoreTree };
static int treeMode,treeView,treeTop;
static int folderBusy(void){return treeMode||treeView;}
/* A new destination must never inherit the previous restore confirmation. */
static int restored,badDigest,previewed;
static unsigned char previewHash[32];
static void forgetResult(void){
 hex[0]=message[0]=0;
 restored=badDigest=previewed=0;
}
static LabPalette info;
enum { InfoWidth=340,InfoHeight=253 };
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
static int scan(StringPtr keep){
 locate(input,here);count=sel=top=partial=0;
 for(int i=1;i<=Max+1;i++){
  Str255 n;CInfoPBRec pb;OSErr e=catalog(input.vol,input.id,n,i,&pb);
  if(e){if(e!=fnfErr)partial=1;break;}
  if(i>Max){partial=1;break;}
  if(is_directory(&pb))continue;
  if(!validLeaf(n)){partial=1;continue;}
  Row *v=&rows[count++];memcpy(v->name,n+1,n[0]);v->name[n[0]]=0;
  v->d=pb.hFileInfo.ioFlLgLen;v->r=pb.hFileInfo.ioFlRLgLen;
  v->type=pb.hFileInfo.ioFlFndrInfo.fdType;
  v->creator=pb.hFileInfo.ioFlFndrInfo.fdCreator;
  v->flags=pb.hFileInfo.ioFlFndrInfo.fdFlags;
  v->archive=pb.hFileInfo.ioFlFndrInfo.fdType=='Shp1'||(n[0]>=4&&!memcmp(n+n[0]-3,".shp",4));
 }
 qsort(rows,count,sizeof(Row),byName);
 if(keep)for(int j=0;j<count;j++)if(keep[0]==strlen(rows[j].name)&&!memcmp(keep+1,rows[j].name,keep[0])){sel=j;position();return 1;}
 return 0;
}
#include "Folder.h"
#include "Review.h"
static void controls(void){
 LabEnable(ReviewPackage,canReview());
 LabEnable(PackTree,!job.active&&!folderBusy());
 LabEnable(InspectTree,!job.active&&!folderBusy());
 LabEnable(RestoreTree,treeView);
 if(folderBusy()){
  LabRange(Scroll,treeTop,treeView&&tree.count>Page?tree.count-Page:0);
  LabEnable(Scroll,treeView&&tree.count>Page);
  LabEnable(Refresh,treeView);LabEnable(To,treeView);LabEnable(From,0);
  LabEnable(Pack,0);LabEnable(Verify,0);LabEnable(Restore,0);LabEnable(Stop,treeMode!=0);
  LabPaletteRefresh(&info);LabRefresh();return;
 }
 LabRange(Scroll,top,count>Page?count-Page:0);
 LabEnable(Scroll,!job.active&&count>Page);LabEnable(Refresh,!job.active);
 int ar=count&&rows[sel].archive;
 LabEnable(From,!job.active);LabEnable(To,!job.active);LabEnable(Stop,job.active);
 LabEnable(Pack,!job.active&&count&&!ar);LabEnable(Verify,!job.active&&ar);LabEnable(Restore,!job.active&&ar);
 LabPaletteRefresh(&info);LabRefresh();
}
/* A leaf may differ only at the end, especially after Pack adds .shp. */
static void leaf(int x,int y,int width,char *name){
 int n=strlen(name);
 if(n>8&&TextWidth(name,0,n)>width){
  int tail=TextWidth(name,n-6,6);
  clipped(x,y,width-tail,name);
  label(x+width-tail,y,name+n-6);
 }else label(x,y,name);
}

/* Folded sheet for an original, bound packet for an archive. The Kind
   column remains readable even with a monochrome selection. */
static void fileMark(int x,int y,int archive){
 boxFill(x,y,13,15,FamilyGrid);
 boxFill(x+1,y+1,11,13,archive?FamilyHoney:paper);
 if(archive){
  boxFill(x+5,y+1,3,13,FamilyRust);
  boxFill(x+1,y+6,11,3,FamilyRust);
 }else{
  boxFill(x+8,y,5,5,FamilyGrid);
  boxFill(x+9,y+1,3,3,FamilyBlue);
  boxFill(x+3,y+7,7,2,sea);
  boxFill(x+3,y+10,5,2,grape);
 }
}

/* Keep the folder columns tied to the catalog, even while the inspector
   is showing a verified payload with quite different fork lengths. */
static void treeBrowser(void){
 LabFieldFrame(12,100,W-24,22+Page*Pitch,0);
 bevel(12,100,W-24,22,platinum,0);
 font(10,bold,ink);label(20,115,"#");label(59,115,"Parent");label(119,115,"Name");
 label(336,115,"Kind");label(404,115,"Data bytes");label(495,115,"Resource bytes");
 for(int i=treeTop;i<tree.count&&i<treeTop+Page;i++){
  int y=ListY+Pitch*(i-treeTop);TreeNode *n=tree.nodes+i;
  boxFill(12,y,W-40,Pitch,i%2?FamilyMist:paper);
  font(10,0,ink);number(45,y+13,i+1);
  if(i)number(96,y+13,n->parent+1);else label(59,y+13,"Root");
  char name[32];memcpy(name,n->name+1,n->name[0]);name[n->name[0]]=0;
  leaf(119,y+13,209,name);label(336,y+13,n->dir?"Folder":"File");
  if(!n->dir){number(468,y+13,original[i].data);number(572,y+13,original[i].resource);}
 }
 font(10,bold,LabText());label(12,350,"Parent gives the containing folder number. Restore creates a new root in Target.");
 font(10,0,LabText());label(12,367,"Command-E restores. Command-U returns to files.");
}
static void browser(void){
 char text[64];
 int end=W-28;
 LabFieldFrame(12,100,W-24,22+Page*Pitch,0);
 bevel(12,100,W-24,22,platinum,0);
 sprintf(text,"%d file%s%s",count,count==1?"":"s",partial?" (partial)":"");
 font(10,bold,ink);label(20,115,text);label(215,115,"Kind");
 label(302,115,"Data bytes");label(398,115,"Resource bytes");label(507,115,"Last action");
 familyRule(12,120,W-24);
 for(int i=top;i<count&&i<top+Page;i++){
  Row *v=rows+i;
  int y=ListY+Pitch*(i-top),selected=i==sel;
  boxFill(12,y,end-12,Pitch,selected?labSelection(0):i%2?FamilyMist:paper);
  fileMark(17,y+2,v->archive);
  font(10,0,selected?labSelection(1):ink);
  leaf(35,y+13,170,v->name);
  label(215,y+13,v->archive?"Archive":"Original");
  number(359,y+13,v->d);number(480,y+13,v->r);
  if(selected&&badDigest)label(507,y+13,"Mismatch");
  else if(selected&&hex[0])label(507,y+13,restored?"Restored":job.mode==PackOne?"Packed":"Verified");
 }
 if(!count){
  font(10,0,ink);label(22,147,"Choose a folder with files.");
 }
 font(10,bold,LabText());
 label(12,350,hex[0]?(restored?"Restored file":"Stored file"):"Selection");
 font(10,0,LabText());
 if(hex[0]){
  char name[32];memcpy(name,job.head+9,job.head[8]);name[job.head[8]]=0;
  leaf(12,367,262,name);
 }else if(count)leaf(12,367,262,rows[sel].name);
}

/* Preserve all four bytes, including spaces. Control codes and non-ASCII
   values are unambiguous in hexadecimal even with a different script. */
static void finderCode(int x,int y,uint32_t code){
 char s[12];
 for(int i=0;i<4;i++){
  unsigned b=(code>>(24-i*8))&255;
  if(b<32||b>126){sprintf(s,"$%08lX",(unsigned long)code);label(x,y,s);return;}
  s[i+1]=b;
 }
 s[0]=s[5]='\'';s[6]=0;label(x,y,s);
}

static void inspector(void){
 int x=0,w=InfoWidth,left=10,right=w-10;
 int result=hex[0]!=0,packed=result&&job.mode==PackOne;
 Row *v=rows+sel;
 char output[32],flags[12];
 boxFill(0,0,w,InfoHeight,paper);
 boxFill(x,0,w,22,FamilyNight);
 font(10,bold,paper);
 if(treeView){
  label(left,15,"Folder preview");font(10,0,ink);
  label(left,51,"Check the parent numbers in the main window.");
  label(left,70,"Restore checks each file again before saving.");return;
 }
 label(left,15,result?"Archive contents":count&&v->archive?"Archive on disk":"File on disk");
 font(10,0,FamilyBlue);label(right-79,15,"Logical bytes");
 if(!count){
  font(12,bold,ink);label(left,51,"Inspect a file");
  font(10,0,muted);label(left,71,"Select an original to see its two forks.");
  label(left,88,"Verify an archive to preview its contents.");
  return;
 }

 /* Never interpret the header of an unchecked input as file metadata.
    Parcel masks the Finder's initialized bit when publishing a restore. */
 uint32_t d=result?job.size[0]:v->d,r=result?job.size[1]:v->r;
 meter(left,32,w-20,14,d,r);
 int mid=x+w/2;
 font(10,bold,sea);label(left,63,"Data");number(mid-9,63,d);
 font(10,bold,FamilySage);label(mid,63,"Resource");number(right,63,r);
 boxFill(x,74,w,42,FamilyMist);
 font(10,0,muted);label(left,88,"Type");label(left+110,88,"Creator");label(left+222,88,"Finder flags");
 font(10,0,ink);TextFont(4);
 finderCode(left,106,result?read32(job.head+40):v->type);
 finderCode(left+110,106,result?read32(job.head+44):v->creator);
 sprintf(flags,"$%04X",(unsigned)(result?read32(job.head+48)&0xfeff:v->flags));
 label(left+222,106,flags);

 font(10,bold,ink);label(left,134,"SHA-256");
 font(10,bold,badDigest?FamilyRust:result&&!packed?FamilySage:muted);
 label(left+70,134,badDigest?"Checksum mismatch":job.active?"In progress":packed?"Written, verify to compare":
       result?"Matched header and both forks":v->archive?"Unchecked":"Available after packing");
 font(10,0,ink);
 if(result){
  TextFont(4);
  for(int i=0;i<2;i++){
   char line[40],*s=hex+32*i;
   sprintf(line,"%.8s %.8s %.8s %.8s",s,s+8,s+16,s+24);
   label(left,152+i*15,line);
  }
 }else if(badDigest){
  label(left,154,"Get a fresh copy from a trusted source.");
 }else if(!job.active){
  label(left,154,v->archive?"Verify to check the contents without writing.":"Pack saves both forks beside the original.");
 }
 familyRule(x,179,w);
 boxFill(x,181,w,InfoHeight-181,0xf6f5eb);
 if(badDigest){
  font(10,bold,ink);label(left,198,"Contents unavailable");
  font(10,0,ink);label(left,218,"The stored name and fork sizes could be wrong.");
  label(left,236,"No file restored.");return;
 }
 font(10,bold,ink);label(left,198,result&&restored?"File restored":v->archive?"Restore preview":"Pack preview");
 font(10,0,muted);label(left,214,"Name");label(left,229,v->archive?"To":"Beside");
 font(10,bold,ink);
 if(result){
  memcpy(output,job.head+9,job.head[8]);output[job.head[8]]=0;
 }else if(!v->archive)sprintf(output,"%.27s.shp",v->name);
 else strcpy(output,job.active?"Reading archive...":"Verify to see the file name");
 leaf(left+52,214,w-72,output);
 leaf(left+52,229,w-72,v->archive?there:v->name);
 font(10,0,muted);label(left,245,result&&restored?"Both forks saved. Target changes the folder.":"Existing files are never replaced.");
}

static void prepareInfo(void){
 Rect screen=qd.screenBits.bounds;
 int fits=screen.right>=W+InfoWidth+32;
 int x=fits?(screen.right-W-InfoWidth-16)/2:8;
 int y=(screen.bottom-H+36)/2;
 MoveWindow(LabWindow(),x,y,false);
 LabPaletteOpen(&info,"File Information",'J',"SheepArchive Info Prefs",'ShA1',
                fits?x+W+16:screen.right-InfoWidth-9,
                fits?y:y+116,InfoWidth,InfoHeight,1,inspector);
}

static void drawPage(void){
 unsigned long fg=LabText();
 boxFill(0,0,W,H,LabSurface());familyBar(W,151,"SheepArchive","Fork inspector");
 boxFill(12,51,W-24,23,FamilyNight);
 font(10,bold,paper);
 if(job.active){
  unsigned long total=job.size[0]+job.size[1];
  clipped(21,67,255,message);
  meter(284,57,W-305,11,job.done,total-job.done);
 }else clipped(21,67,W-42,message[0]?message:!count?"Use Source to choose a folder.":
       rows[sel].archive?"Verify to preview the file. Restore checks it again before saving.":
       "Pack creates a .shp archive in the source folder.");
 font(10,bold,fg);label(12,91,"Source");label(286,91,"Target");
 font(10,0,fg);leaf(66,91,200,here);
 leaf(359,91,W-371,there);
 if(treeView)treeBrowser();else browser();
 familyFooter(W,H,"File menu packs or inspects whole folders. Command-J toggles File Information.",hex[0]&&job.mode!=PackOne?FamilySage:FamilySky);
}
static void clearTarget(void){
 restored=0;target.folder.id=0;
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
 OSErr e=chooseFolder(&folder,"Choose a writable target folder");
 if(e==userCanceledErr){strcpy(message,"Canceled. Target unchanged.");return 0;}
 RestoreTarget next={0};
 if(!e)e=inspectDestination(folder,&next);
 if(e){clearTarget();writeError(e,0);return 0;}
 restored=0;target=next;
 memcpy(there,target.name+1,target.name[0]);there[target.name[0]]=0;
 strcpy(message,"New target selected.");
 return 1;
}
static void complete(OSErr e){
 hex[0]=0;
 if(job.cleanup)sprintf(message,"Cleanup error %d. Check for a temporary file.",job.cleanup);
 else if(e==BadDigest)strcpy(message,"Checksum mismatch. Nothing restored. Get a fresh copy.");
 else if(e==BadParcel||e==eofErr)strcpy(message,"Invalid archive name, size or header. Check the original file.");
 else if(e==dupFNErr)strcpy(message,job.mode==PackOne?"Name in use. Move the old archive before packing again.":"Name in use. Nothing replaced. Choose a different Target.");
 else if(e==userCanceledErr)strcpy(message,"Stopped. Nothing saved. Repeat the command to start over.");
 else if(e==SourceChanged&&job.expectedFile)strcpy(message,"Download changed. Verify Local in SheepFetch and inspect again.");
 else if(e==SourceChanged)strcpy(message,"Source changed. Refresh and retry. No output published.");
 else if(e)writeError(e,job.mode==PackOne);
 else{
  strcpy(message,job.mode==PackOne?"Packed both forks. Choose Verify to read the archive back.":job.mode==CheckOne?"Verified. The stored SHA-256 matches.":"Restored both forks. The stored SHA-256 matches.");
 }
 /* A partial rescan can miss the archive. Never attach the completed
    operation to whichever row happens to sort first. */
 int found=scan(!e&&job.mode==PackOne?job.target.name:job.source.name);
 badDigest=e==BadDigest&&found;
 restored=!e&&found&&job.mode==ExtractOne;
 if(!found)previewed=0;
 if(!e&&found){
  digestHex(hex,job.hash);
  memcpy(previewHash,job.hash,sizeof previewHash);
  previewed=1;
  if(canReview())strcpy(message,"Verified app package. Command-K opens it for review in SheepPkg.");
 }
 if(!e&&!found)strcat(message," Archive no longer listed.");
 controls();
}
#include "FolderUI.h"
static unsigned idle(void){
 static int prepared;
 if(!prepared){prepared=1;prepareInfo();}
 if(treeMode)return treeIdle();
 if(!job.active)return 30;
 OSErr e=parcelStep(&job);
 if(!job.active){complete(e);return 30;}
 sprintf(message,"%s %s fork   %lu KiB done",
         job.mode==PackOne?"Packing":job.mode==CheckOne?"Checking":"Restoring",
         job.phase?"resource":"data",(unsigned long)job.done/1024);
 LabInvalidate(12,51,W-24,23);return 1;
}
static void action(int id){
 if(job.active){if(id==Stop)complete(parcelEnd(&job,userCanceledErr));return;}
 if(folderBusy()||id==PackTree||id==InspectTree||id==RestoreTree){treeAction(id);return;}
 if(id==ReviewPackage){reviewPackage();return;}
 if(id==Stop)return;
 if(id==Scroll){top=LabValue(Scroll);LabRefresh();return;}
 if(id==To){chooseTarget();controls();return;}
 if(id==From||id==Refresh){
  OSErr e=0;
  if(id==From)e=chooseFolder(&input,"Choose source folder");
  if(e)strcpy(message,"Folder unchanged.");
  else{forgetResult();scan(NULL);}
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
 /* Keep the expected contents across cancelled or failed restores. A
    retry must not silently accept the parcel that just failed the check. */
 if(id==Restore){hex[0]=message[0]=0;restored=badDigest=0;}
 else forgetResult();
 FSSpec src={0};src.vRefNum=input.vol;src.parID=input.id;
 src.name[0]=strlen(rows[sel].name);memcpy(src.name+1,rows[sel].name,src.name[0]);
 OSErr e=parcelStart(&job,id==Pack?PackOne:id==Verify?CheckOne:ExtractOne,src,id==Restore?target.folder:input,1);
 if(!e&&id!=Pack)bindDownload(&src);
 if(!e&&id==Restore&&previewed)job.expected=previewHash;
 if(e)complete(e);else controls();
}
static void key(int c){
 if(c==27){action(Stop);return;}
 if(treeView){
  if(c==30&&treeTop)treeTop--;
  else if(c==31&&treeTop+Page<tree.count)treeTop++;
  controls();return;
 }
 if(folderBusy()||job.active||!count)return;
 if(c==30&&sel)sel--;
 else if(c==31&&sel+1<count)sel++;
 else return;
 forgetResult();position();controls();
}
static void click(Point pt){
 if(folderBusy()||job.active||pt.h<12||pt.h>=W-28||pt.v<ListY||pt.v>=ListY+Page*Pitch)return;
 int i=top+(pt.v-ListY)/Pitch;
 if(i<count&&sel!=i){sel=i;forgetResult();controls();}
}
int main(void){
 static const LabItem menu[]={{"Source Folder...",'O',From},{"Destination...",'D',To},{"Pack",'P',Pack},{"Verify",'V',Verify},{"Restore",'R',Restore},{"Review in SheepPkg",'K',ReviewPackage},{"Pack Folder...",'B',PackTree},{"Inspect Folder",'I',InspectTree},{"Restore Folder...",'E',RestoreTree},{"Stop",'.',Stop},{"Refresh",'U',Refresh},{"Quit",'Q',LabQuit},{NULL,0,0}};
 if(!LabBeginSized("SheepArchive",&W,&H,624,408,menu))return 1;
 Folder base;if(appFolder(&base))return 1;
 input=nearby(base,"Inbox");clearTarget();
 const char *names[]={"Source...","Target...","Pack","Verify","Restore","Stop"};
 int stride=(W-158)/6;
 for(int i=0;i<6;i++)if(!LabButton(i+1,names[i],151+stride*i,12,stride-5))return 1;
 if(!LabScroll(Scroll,W-28,ListY,Page*Pitch,Page))return 1;
 scan(NULL);controls();
 listenReview('ShA1','pkgF',inspectDownload);
 LabRun((LabActions){drawPage,action,click,key,idle});
 closeReview('ShA1','pkgF');
 if(piece.active)parcelEnd(&piece,userCanceledErr);
 if(job.active)parcelEnd(&job,userCanceledErr);
 return 0;
}
