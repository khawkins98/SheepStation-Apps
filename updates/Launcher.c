#include "LabKit.h"
#include "Platinum.h"
#include "Install.h"

/* SheepPkg uses its own folder for Packages and Installed. A creator-only
   lookup could switch to a copy managing a different installation. */
static OSErr locateManager(ProcessSerialNumber *found){
    Folder home;
    OSErr e=appFolder(&home);
    if(e)return e;
    FSSpec app=childSpec(home,"SheepPkg");
    CInfoPBRec pb;
    e=fileInfo(&app,&pb);
    if(e)return e;
    enum { kIsAlias=0x8000 };
    FInfo info=pb.hFileInfo.ioFlFndrInfo;
    if(is_directory(&pb)||(info.fdFlags&kIsAlias)||
       info.fdType!='APPL'||info.fdCreator!='ShP1')return paramErr;

    ProcessSerialNumber psn={0,kNoProcess};
    while(GetNextProcess(&psn)==noErr){
        ProcessInfoRec pi={0};
        FSSpec actual;
        pi.processInfoLength=sizeof pi;
        pi.processAppSpec=&actual;
        if(!GetProcessInformation(&psn,&pi)&&pi.processSignature==info.fdCreator&&
           actual.vRefNum==app.vRefNum&&actual.parID==app.parID&&
           actual.name[0]==app.name[0]&&!memcmp(actual.name,app.name,app.name[0]+1))
            {*found=psn;return noErr;}
    }
    LaunchParamBlockRec block={0};
    block.launchBlockID=extendedBlock;
    block.launchEPBLength=extendedBlockLen;
    block.launchControlFlags=launchContinue;
    block.launchAppSpec=&app;
    e=LaunchApplication(&block);
    if(!e)*found=block.launchProcessSN;
    return e;
}

/* Target only the verified sibling. The event cannot select or install a package. */
static OSErr showPanel(void){
    ProcessSerialNumber psn;
    OSErr e=locateManager(&psn);
    AEAddressDesc address={typeNull,NULL};
    AppleEvent event={typeNull,NULL},reply={typeNull,NULL};
    if(!e)e=AECreateDesc(typeProcessSerialNumber,&psn,sizeof psn,&address);
    if(!e)e=AECreateAppleEvent('ShP1','sUpd',&address,kAutoGenerateReturnID,kAnyTransactionID,&event);
    if(!e)e=AESend(&event,&reply,kAEWaitReply|kAENeverInteract,kAENormalPriority,600,NULL,NULL);
    if(!e){
        int32_t err=0;DescType type;Size n;
        OSErr status=AEGetParamPtr(&reply,'errn',typeSInt32,&type,(Ptr)&err,sizeof err,&n);
        if(!status)e=err;
        else if(status!=errAEDescNotFound)e=status;
    }
    if(!e)e=SetFrontProcess(&psn);
    AEDisposeDesc(&reply);AEDisposeDesc(&event);AEDisposeDesc(&address);
    return e;
}
static OSErr problem;
static void warning(void){
    boxFill(0,0,366,114,LabSurface());
    font(12,bold,LabText());label(14,24,"Software Update could not open.");
    font(11,0,LabText());
    label(14,48,problem==userCanceledErr?"Finish the current task in SheepPkg first.":
          "Keep the matching SheepPkg beside Sheep Update.");
    char text[64];sprintf(text,"Close this window and try again. (%d)",(int)problem);
    label(14,72,text);
}
int main(void){
    static const LabItem items[]={{"Quit",'Q',LabQuit},{NULL,0,0}};
    if(!LabBegin("Software Update",366,114,items))return 1;
    problem=showPanel();
    if(problem)LabRun((LabActions){warning,NULL,NULL,NULL,NULL});
    return 0;
}
