#pragma once
/* One event loop owns every view. No Apple Event can start a transaction. */
static int centerControls(void){
    return LabButton(71,"Updates",12,369,94)&&LabButton(72,"Installed",113,369,94)&&
           LabButton(73,"Sources",214,369,94)&&LabButton(74,"Advanced",315,369,109)&&
           LabButton(75,"Software Update",446,369,166)&&
           LabButton(76,"Discover",214,369,94)&&LabButton(Local,"Choose Catalog...",32,269,164)&&
           LabButton(SetupButton,"Set Up...",493,38,119)&&
           LabButton(ReviewButton,"Release Notes",460,309,138);
}
/* LabKit invalidates the initial content rectangle. Start at the largest
   size and only shrink within it, keeping other apps and their pins stable. */
static void centerLayout(const char *title,short width,short height){
    static short previous=624;
    WindowPtr window=LabWindow();
    Str255 text;LabPString(text,title);SetWTitle(window,text);
    if(previous!=width){
        Rect screen=qd.screenBits.bounds;
        SizeWindow(window,width,height,true);
        MoveWindow(window,(screen.right-width)/2,(screen.bottom-height+36)/2,false);
        previous=width;
    }
    LabRefresh();
}
static void navigate(int id){
    int full=id==Advanced;
    page=full||id==Discover||id==Sources||id==Setup?id:Managed;
    if(page==Setup)setupResult=NULL;
    int center=page!=Managed&&!full;
    scheduling=confirm=reading=0;
    panel=id==Home;
    for(int i=Again;i<=Notes;i++){LabVisible(i,0);LabEnable(i,0);}
    for(int i=0;i<managedPage.rows;i++)LabVisible(Box+i,0);
    for(int i=UpdateNow;i<=Done;i++)LabVisible(i,0);
    for(int i=ManualFirst;i<=ManualLast;i++)LabVisible(i,full);
    for(int i=71;i<=76;i++)LabVisible(i,center&&(page==Discover?i!=76:i!=73));
    LabVisible(SetupButton,center);
    LabTitle(SetupButton,page==Setup?"Back":"Set Up...");
    LabEnable(ReviewButton,1);
    LabVisible(ReviewButton,page==Discover||page==Setup);
    LabTitle(ReviewButton,page==Setup?"Add Shortcut":"Release Notes");
    LabVisible(Local,page==Sources);
    centerLayout(full?"SheepPkg - Advanced":page==Discover?"SheepPkg - Discover":
              page==Sources?"SheepPkg - Sources":page==Setup?"SheepPkg - Set Up":"SheepStation Software Update",
              page==Managed?W:624,page==Managed?H:414);
    LabTitle(Switch,full?"Refresh":"Installed");
    LabEnable(Switch,1);
    if(full){
        LabEnable(Again,1);LabRenameCommand(Again,"Refresh Catalog");
        LabTitle(Run,"Install");LabEnable(Run,1);
        manualEnter();return;
    }
    if(page==Discover)browse(category,selection);
    if(page!=Managed)return;
    if(panel)refresh();
    else{openHistory=id==Library;check(0);}
}
static pascal OSErr showSoftwareUpdate(const AppleEvent *event,AppleEvent *reply,long id){
    (void)event;(void)reply;(void)id;
    if(busy()||manualBusy()||confirm||scheduling)return userCanceledErr;
    navigate(Home);return noErr;
}
#include "Discover.h"
static void paintCenter(void){
    unsigned long fg=LabText(),bg=LabSurface();
    boxFill(0,0,624,414,bg);
    if(page==Discover){categories();paintFeature();return;}
    emblem(18,23,page==Setup?129:128);
    font(16,bold,fg);label(65,36,page==Setup?"Control Panels shortcut":"Software Sources");
    font(11,0,fg);label(65,57,"SheepPkg");
    bevel(12,87,600,263,paper,1);
    if(page==Setup){
        font(14,bold,ink);label(32,121,"Open Software Update from the Apple menu");
        font(12,0,ink);
        label(32,153,"Add a Finder alias named SheepStation Update to Control Panels.");
        label(32,174,"It opens Software Update in this copy of SheepPkg.");
        label(32,209,"Keep the whole Sheep Updates folder on your startup disk.");
        label(32,230,"Existing items and Apple's Software Update stay in place.");
        label(32,251,"To undo this, remove just the SheepStation Update alias.");
        font(11,bold,ink);label(32,323,setupResult?setupResult:"Choose Add Shortcut to continue.");
        return;
    }
    Folder folder;
    int missing=depotFolder("Packages",0,&folder);
    font(14,bold,ink);label(32,121,"Managed catalog");
    font(12,0,ink);
    label(32,151,missing?"Packages folder unavailable.":"Packages folder beside SheepPkg");
    label(32,171,"Update Now checks the packages supplied by your host.");
    font(14,bold,ink);label(32,219,"Other local packages");
    font(12,0,ink);label(32,248,"Choose a trusted folder to inspect in Advanced.");
}
