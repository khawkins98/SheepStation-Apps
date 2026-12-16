#pragma once
/* Match the Finder alias made on 9.2.2. Only a new staging file may be
   written. Never resolve, update or remove an existing Control Panels item. */
static const char *setupResult;
static OSErr storeAliasResource(Handle data,OSType type,short id){
    AddResource(data,type,id,(ConstStr255Param)"");
    OSErr e=ResError();
    if(e){DisposeHandle(data);return e;}
    WriteResource(data);
    return ResError();
}
static OSErr writeShortcut(FSSpec *temp,FSSpec *launcher){
    short old=CurResFile();
    FSpCreateResFile(temp,'SUd1','adrp',smSystemScript);
    OSErr e=ResError();
    if(e)return e;
    short file=FSpOpenResFile(temp,fsRdWrPerm);
    if(file==-1)return ResError()?ResError():ioErr;
    AliasHandle link=NULL;
    e=NewAlias(NULL,launcher,&link);
    if(!e)e=storeAliasResource(link,'alis',0);
    const OSType types[]={'ICN#','icl4','icl8','ics#','ics4','ics8'};
    for(int i=0;i<6&&!e;i++){
        UseResFile(old);
        Handle icon=Get1Resource(types[i],129);
        if(!icon){e=resNotFound;break;}
        e=HandToHand(&icon);
        if(!e){
            UseResFile(file);
            e=storeAliasResource(icon,types[i],-16496);
        }
    }
    CloseResFile(file);
    if(!e)e=ResError();
    UseResFile(old);
    if(e)return e;
    FInfo info;
    e=FSpGetFInfo(temp,&info);
    if(e)return e;
    info.fdFlags=0x8400; /* alias, custom icon, Finder supplies position */
    e=FSpSetFInfo(temp,&info);
    if(e)return e;
    FSSpec resolved=*temp;
    Boolean folder=false,alias=false;
    e=ResolveAliasFile(&resolved,true,&folder,&alias);
    if(e)return e;
    if(!alias||folder||resolved.vRefNum!=launcher->vRefNum||resolved.parID!=launcher->parID||
       resolved.name[0]!=launcher->name[0]||
       memcmp(resolved.name,launcher->name,launcher->name[0]+1))return paramErr;
    return noErr;
}
static void installShortcut(void){
    Folder home,cp;
    int32_t dir=0;
    OSErr e=appFolder(&home);
    if(!e)e=FindFolder(-32768,kControlPanelFolderType,false,&cp.vol,&dir);
    if(e){setupResult="Cannot locate Control Panels.";return;}
    cp.id=dir;
    if(home.vol!=cp.vol){
        setupResult="Copy Sheep Updates to the startup disk first.";return;
    }
    FSSpec launcher=childSpec(home,"Sheep Update");
    FInfo info;
    if(FSpGetFInfo(&launcher,&info)||info.fdType!='APPL'||info.fdCreator!='SUd1'||
       (info.fdFlags&0x8000)){
        setupResult="Keep the Sheep Update launcher beside SheepPkg.";return;
    }
    FSSpec destination=childSpec(cp,"SheepStation Update");
    CInfoPBRec pb;
    e=fileInfo(&destination,&pb);
    if(e!=fnfErr){
        setupResult=e?"Cannot check Control Panels.":"Name already in use. Existing item left in place.";
        return;
    }
    char leaf[32];sprintf(leaf,"Sheep alias %08lx",TickCount());
    FSSpec temp=childSpec(cp,leaf);
    e=FSpCreate(&temp,'SUd1','adrp',smSystemScript);
    if(e){setupResult="Cannot create the shortcut. Check disk access.";return;}
    e=writeShortcut(&temp,&launcher);
    if(!e)e=FSpRename(&temp,destination.name);
    if(e){
        static char error[76];
        if(FSpDelete(&temp))sprintf(error,"Remove %s in Control Panels.",leaf);
        else sprintf(error,"Shortcut failed (%d). No item replaced.",(int)e);
        setupResult=error;
    }else setupResult="Added SheepStation Update to Control Panels.";
}
