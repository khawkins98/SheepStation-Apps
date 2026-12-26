#include "LabKit.h"
#include "PackageList.h"
#include "Install.h"
#include "Depot.h"

typedef struct {
    const char *leaf,*name;
    unsigned long version,bytes;
    const char *digest,*summary,*notes;
} Release;
#include "Releases.h"

enum { Again=1, Switch, Run, Notes, Box=10, W=369, H=404,
       Count=sizeof releases/sizeof releases[0], Ready, Checking, Installing, Failed, Cancelled };
enum { FirstOffer=2, Apps=Count-FirstOffer };
_Static_assert(Apps==14,"Review collection indices and the three Monitor releases");

typedef struct {const Release *offer,*current,*previous; int selected;} Row;
static Row rows[Count],*list[Count],*active;
static int total,count,row,phase,history,reading,confirm,indexNext,completed;
static Folder source,root,stage;
static Parcel job;
static FSSpec pending;
static int staged,written,extracted;
static char status[96],detail[96];
#include "Panel.h"
#include "Manual.h"
#include "Shortcut.h"
enum { Discover=61, Updates, Library, Sources, Advanced, Local, Managed, Setup, SetupButton=77, ReviewButton, AllOffers };
static int page=Discover, openHistory, category, selection;
static int firstRow(void){return pageStart(managedPage,row);}
static void searchKey(int c);
static void discoverClick(Point p);
static int chooseFeature;
static void browse(int group,int app);
static void openFeature(void);
static const Release *featured;
static LabActions manual;
static const LabItem menu[]={
    {"Discover",'D',Discover},{"Software Update",'P',Home},
    {"Updates",'T',Updates},{"My Applications",'M',Library},
    {"Sources",'S',Sources},{"Advanced",'K',Advanced},
    {"Set Up Shortcut...",0,Setup},
    {"Check Again",'R',Again},{"Install",'I',Run},{"Release Notes",'L',Notes},
    {"Select All",'A',AllOffers},{"Installed",'U',Switch},{"SheepFetch Downloads",'H',ManualDepot},
    {"Quit",'Q',LabQuit},{NULL,0,0}
};

static int busy(void){return phase==Checking||phase==Installing;}
#include "Progress.h"
/* Install consumes the checked set across every page. Rollback consumes
   the focused row itself, so its confirmation must lock focus as well. */
static int canBrowseRows(void){return phase==Ready&&!reading&&!(confirm&&history);}
static const Release *shown(int i){return history?list[i]->current:list[i]->offer;}
static int selected(void){
    int n=0;
    for(int i=0;i<count;i++)n+=list[i]->selected;
    return n;
}
static void refresh(void){
    if(page!=Managed)return;
    panelRefresh();
    for(int id=Again;id<=Run;id++)LabVisible(id,!panel);
    if(panel){
        LabEnable(Again,!scheduling);
        LabRenameCommand(Again,"Update Now");
        for(int id=Switch;id<=Notes;id++)LabEnable(id,0);
        LabVisible(Notes,0);
        for(int i=0;i<managedPage.rows;i++)LabVisible(Box+i,0);
        LabRefresh();
        return;
    }
    int edit=phase==Ready&&!reading;
    LabRenameCommand(Again,"Check Again");
    LabEnable(Again,!busy()&&!reading&&!confirm);
    LabTitle(Switch,busy()||confirm?"Cancel":history?"Updates":"Installed");
    LabEnable(Switch,!reading&&(phase==Ready||busy()));
    LabTitle(Run,confirm?"Confirm":history?"Roll Back":"Install");
    LabEnable(Run,edit&&(history?(count&&list[row]->previous):selected()));
    LabVisible(Notes,count&&phase==Ready&&!confirm);
    LabEnable(Notes,count&&phase==Ready&&!confirm);
    LabTitle(Notes,reading?"Back to List":"Release Notes");
    for(int i=0;i<managedPage.rows;i++){
        int slot=firstRow()+i;
        int show=edit&&!history&&slot<count;
        LabVisible(Box+i,show);
        LabEnable(Box+i,show&&!confirm);
        if(show)LabSet(Box+i,list[slot]->selected);
    }
    LabRefresh();
}

static OSErr known(const char *name,int old,const Release **out,RecordV1 *rec){
    *out=NULL;
    OSErr e=installed(root,name,old,rec,1);
    if(e==fnfErr)return 0;
    if(e)return e;
    char hex[65];digestHex(hex,rec->hash);
    for(int i=0;i<Count;i++){
        const Release *r=&releases[i];
        if(!strcmp(name,r->name)&&!strcmp(hex,r->digest)){*out=r;return 0;}
    }
    /* installed(...,1) already rehashed the receipt header and both forks.
       Historical pins permit review and rollback only, never extraction. */
    for(unsigned i=0;i<sizeof historyPins/sizeof historyPins[0];i++){
        const Release *r=&historyPins[i].prior;
        if(!strcmp(name,r->name)&&!memcmp(rec->hash,historyPins[i].hash,32)){
            *out=r;return 0;
        }
    }
    return Unmanaged;
}

static void cleanup(void){
    if(!staged)return;
    if(checkStage(stage,root,&pending)){job.cleanup=1;staged=written=extracted=0;return;}
    FSSpec f=childSpec(stage,"SheepPkg Receipt");
    if(written&&FSpDelete(&f))job.cleanup=1;
    f=childSpec(stage,active->offer->name);
    if(extracted&&deleteOwned(&job.owner,&f))job.cleanup=1;
    if(FSpDelete(&pending))job.cleanup=1;
    staged=written=extracted=0;
}
static void fail(OSErr e){
    featured=NULL;
    if(job.active)parcelEnd(&job,e);
    if(e==Interrupted)staged=written=extracted=0;
    else cleanup();
    if(batchCount)batchFirst=pageStart(managedPage,checkingFiles?indexNext:completed);
    phase=Failed;count=confirm=reading=0;
    strcpy(status,e==userCanceledErr?"Cancelled.":e==BadDigest?"Package check failed.":
           e==Unmanaged?"Unknown or changed installation.":e==fnfErr?"Package missing.":"Update stopped.");
    /* A cancelled transfer can still leave staging files. Only promise a
       simple retry when cleanup succeeded. */
    if(e==Interrupted||job.cleanup)strcpy(detail,"Check staging and retained folders in Finder.");
    else if(e==userCanceledErr){
        phase=Cancelled;
        strcpy(detail,checkingFiles?"Package check cancelled.":"Installation cancelled.");
    }
    else sprintf(detail,"%d installed this run. Check again. (%d)",completed,(int)e);
    refresh();
}
static void review(const char *message){
    batchCount=0;
    Folder found;
    OSErr e=depotFolder("Installed",0,&found);
    if(e&&e!=fnfErr){fail(e);return;}
    int exists=!e;
    if(exists)root=found;
    count=row=confirm=reading=0;
    for(int i=0;i<total;i++){
        Row *p=rows+i;
        const char *name=p->offer->name;
        p->current=p->previous=NULL;
        if(exists){
            RecordV1 rec;
            e=known(name,0,&p->current,&rec);
            if(!e)e=known(name,1,&p->previous,&rec);
            if(e){fail(e);return;}
        }
        p->selected=p->current&&p->offer->version>p->current->version;
        if(history?p->current!=NULL:(!p->current||p->selected))list[count++]=p;
    }
    phase=Ready;
    strcpy(status,message?message:history?"Installed applications":count?"Choose applications.":"Everything is up to date.");
    strcpy(detail,"SheepStation Software Update");
    refresh();
}

static const Release *transfer;
static void start(const Release *r){
    transfer=r;
    FSSpec package=childSpec(source,r->leaf);
    OSErr e=parcelStart(&job,phase==Checking?CheckOne:ExtractOne,package,stage,0);
    if(e){fail(e);return;}
    char name[32];
    if(!appHeader(job.head)){fail(BadParcel);return;}
    appName(name,job.head);
    if(strcmp(name,r->name)||read32(job.head+68)!=r->version||
       (uint64_t)job.size[0]+job.size[1]+128!=r->bytes){fail(SourceChanged);return;}
    sprintf(status,"%s %s %lu...",phase==Checking?"Checking":"Installing",name,r->version);
    refresh();
}
/* A timer must not silently reselect an upgrade the user unchecked. Only
   carry choices across an identical offer and installed version. */
static Row choices[Count];
static int nChoices;
static const Release *focus;
static void check(int scheduled){
    nChoices=0;focus=NULL;
    if(scheduled&&!panel&&phase==Ready&&count){
        focus=shown(row);
        for(int i=0;i<count;i++)choices[nChoices++]=*list[i];
    }
    panel=scheduling=0;
    lastCheck=panelTime();
    if(prefs.automatic&&lastCheck&&lastCheck!=prefs.origin){
        PanelPrefs p=prefs;
        p.origin=lastCheck;
        savePrefs(p);
    }
    batchCount=0;
    completed=count=indexNext=total=0;history=openHistory;openHistory=0;
    job.cleanup=0;
    OSErr e=depotFolder("Packages",0,&source);
    if(e){fail(e);return;}
    checkingFiles=1;batchCount=Count;phase=Checking;
    start(releases);
}
static OSErr unchanged(Row *p,RecordV1 *backup){
    const Release *now,*old;
    RecordV1 rec;
    OSErr e=known(p->offer->name,0,&now,&rec);
    if(!e)e=known(p->offer->name,1,&old,backup);
    if(e)return e;
    return now==p->current&&old==p->previous?0:SourceChanged;
}
static void nextInstall(void){
    if(completed==batchCount){
        char msg[60];sprintf(msg,"%d installed. No restart needed.",completed);
        review(msg);
        /* When offers remain, keep the actionable list. Otherwise show
           the completed batch until a new check or view replaces it. */
        if(phase==Ready&&!count){
            batchCount=completed;batchFirst=0;refresh();
        }
        return;
    }
    active=batch[completed];
    char leaf[32];sprintf(leaf,"Staging %08lx",TickCount());
    pending=childSpec(root,leaf);
    LONGINT id=0;
    OSErr e=FSpDirCreate(&pending,smSystemScript,&id);
    if(e){fail(e);return;}
    stage=(Folder){root.vol,id};staged=1;
    start(active->offer);
}
static void navigate(int id);
static unsigned idle(void){
    if(page==Advanced)return manual.idle();
    if(page!=Managed){
        if(page==Discover&&due())navigate(Updates);
        return 30;
    }
    if(!busy()){
        if(!scheduling&&!reading&&!confirm&&(panel||(phase==Ready&&!history))&&due())check(1);
        return busy()?1:30;
    }
    OSErr e=parcelStep(&job);
    if(job.active){LabInvalidate(60,34,296,14);return 1;}
    if(e){fail(e);return 30;}
    extracted=phase==Installing;
    char hex[65];digestHex(hex,job.hash);
    if(strcmp(hex,transfer->digest)){fail(BadDigest);return 30;}
    if(phase==Checking){
        int i=0;
        while(i<total&&strcmp(rows[i].offer->name,transfer->name))i++;
        if(i==total){rows[total++]=(Row){.offer=transfer};}
        else if(rows[i].offer->version<transfer->version)rows[i].offer=transfer;
        if(++indexNext<Count)start(releases+indexNext);
        else{
            review(NULL);
            if(featured&&phase==Ready){
                /* An up-to-date app is absent from the updates list. */
                int offered=0;
                for(int j=0;j<count;j++)if(shown(j)==featured)offered=1;
                if(!offered){history=1;review(NULL);}
                for(int j=0;j<count;j++)if(!strcmp(shown(j)->name,featured->name)){
                    row=j;reading=!chooseFeature;
                    if(chooseFeature&&!history)
                        for(int k=0;k<count;k++)list[k]->selected=k==j;
                    break;
                }
                featured=NULL;refresh();
            }
            if(nChoices){
                for(int j=0;j<count;j++){
                    Row *p=list[j];
                    if(p->offer==focus)row=j;
                    for(int k=0;k<nChoices;k++)
                        if(choices[k].offer==p->offer&&choices[k].current==p->current)
                            p->selected=choices[k].selected;
                }
                refresh();
            }
        }
    }else{
        RecordV1 rec;
        e=unchanged(active,&rec);
        if(!e)e=commitStaged(&job,stage,root,transfer->name,&pending,&written);
        if(e){fail(e);return 30;}
        staged=written=extracted=0;completed++;
        nextInstall();
    }
    return 1;
}
static void rollback(void){
    Row *p=list[row];
    RecordV1 rec;
    OSErr e=unchanged(p,&rec);
    if(!e){
        char leaf[32];sprintf(leaf,"%s Previous",p->offer->name);
        FSSpec old=childSpec(root,leaf);
        e=promote(root,p->offer->name,&old,1,&rec);
    }
    if(e)fail(e);else review("Previous version restored.");
}
static void installSelected(void){
    OSErr e=depotFolder("Installed",1,&root);
    if(e){fail(e);return;}
    checkingFiles=batchCount=0;
    for(int i=0;i<count;i++)if(list[i]->selected)batch[batchCount++]=list[i];
    phase=Installing;nextInstall();
}
static void command(int id){
    if(busy()){if(id==Switch)fail(userCanceledErr);return;}
    if(id==SetupButton)id=page==Setup?Discover:Setup;
    if(id==ReviewButton){
        if(page==Discover)openFeature();
        else if(page==Setup){installShortcut();LabRefresh();}
        return;
    }
    if(id>=71&&id<=76){
        static const int destinations[]={Updates,Library,Sources,Advanced,Home,Discover};
        id=destinations[id-71];
    }
    if(id==Switch&&page!=Managed&&page!=Advanced)id=Library;
    if(id==Setup||id==Discover||id==Home||id==Updates||id==Library||id==Sources||id==Advanced){
        if(confirm||scheduling||manualBusy()){SysBeep(1);return;}
        navigate(id);return;
    }
    if(id==ManualDepot&&page!=Advanced){
        if(confirm||scheduling){SysBeep(1);return;}
        navigate(Advanced);
    }
    if(page==Advanced){
        if(id==Run)id=ManualFirst+2;
        if(id==Again||id==Switch)id=ManualRefresh;
        if(id>=ManualFirst&&id<=ManualDepot)manual.command(id);
        return;
    }
    if(page==Sources&&id==Local){navigate(Advanced);manual.command(ManualFirst);return;}
    if(page!=Managed)return;
    if(panel){
        if(id==UpdateNow||id==Again)check(0);
        else{panelCommand(id);refresh();}
        return;
    }
    if(reading){if(id==Notes){reading=0;refresh();}return;}
    if(confirm){
        if(id==Switch){confirm=0;refresh();}
        else if(id==Run){
            if(history)rollback();
            else{confirm=0;installSelected();}
        }
        return;
    }
    if(id==Again){check(0);return;}
    if(phase!=Ready)return;
    if(id==Switch){history=!history;review(NULL);return;}
    if(id==AllOffers&&!history){
        for(int i=0;i<count;i++)list[i]->selected=1;
    }else if(id==Notes&&count)reading=1;
    else if(id>=Box&&id<Box+managedPage.rows&&firstRow()+id-Box<count&&!history){
        row=firstRow()+id-Box;list[row]->selected^=1;
    }else if(id==Run){
        completed=0;
        if(history){
            if(count&&list[row]->previous)confirm=1;
        }else if(selected()){
            if(prefs.ask){
                confirm=1;
                if(!list[row]->selected){
                    for(int i=0;i<count;i++)if(list[i]->selected){row=i;break;}
                }
            }
            else{installSelected();return;}
        }
    }
    refresh();
}
static void key(int c){
    if(page==Advanced){
        if(c==27&&!manualBusy())navigate(Discover);else manual.key(c);
        return;
    }
    if(page==Discover){searchKey(c);return;}
    if(page!=Managed){
        if(c==27)navigate(Discover);
        else if(page==Sources&&(c==13||c==3))navigate(Updates);
        return;
    }
    if(panel){
        if(scheduling&&(c==27||c==13))command(Done);
        else if(!scheduling&&(c==13||c==3))command(UpdateNow);
        return;
    }
    if(c==27){if(reading)command(Notes);else if(confirm||busy())command(Switch);return;}
    if((c==30||c==31)&&turnBatch(c==30?-1:1))return;
    if(!canBrowseRows())return;
    if(c==32&&count&&!history&&!confirm){command(Box+row%managedPage.rows);return;}
    if(c==30&&row)row--;
    if(c==31&&row+1<count)row++;
    refresh();
}
static void click(Point p){
    if(page==Advanced){manual.click(p);return;}
    if(page==Discover){discoverClick(p);return;}
    if(page!=Managed)return;
    if(panel){
        if(!scheduling&&p.h>=164&&p.h<204&&p.v>=8&&p.v<48)command(UpdateNow);
        return;
    }
    if(p.h>=10&&p.h<54&&p.v>=8&&p.v<52){command(Notes);return;}
    if(batchCount&&!busy()&&p.v>=managedPage.barY){
        int next=pageHit(managedPage,p.h,p.v,batchFirst,batchCount);
        if(next>=0)turnBatch(next<batchFirst?-1:1);
        return;
    }
    if(canBrowseRows()){
        int i=pageHit(managedPage,p.h,p.v,firstRow(),count);
        if(i>=0){row=i;refresh();}
    }
}
#include "Center.h"
void manualInstallMenu(int enabled){
    if(page==Advanced)LabEnable(Run,enabled);
}
int manualReviewPage(void){
    if(busy()||confirm||scheduling||reading||manualBusy())return 0;
    if(page!=Advanced)navigate(Advanced);
    return 1;
}
static void paintPanel(void){
    if(page==Advanced){manual.paint();return;}
    if(page!=Managed){paintCenter();return;}
    unsigned long bg=LabSurface(),fg=LabText();
    char s[120];
    boxFill(0,0,W,H,bg);
    if(panel){paintHome();return;}
    Rect badge;
    SetRect(&badge,16,14,48,46);
    bevel(11,9,42,42,bg,0);
    PlotIconID(&badge,0,0,129);
    font(12,bold,fg);
    label(62,24,reading?"Release notes":confirm?(history?"Restore the previous version?":"Install selected software?"):status);
    font(11,0,fg);
    if(busy()){
        bevel(62,34,288,13,0xeeeeee,1);
        boxFill(64,36,284*job.done/transfer->bytes,9,0x537892);
    }else label(62,43,confirm?(history?"The current copy will be retained.":"Review checked items. Cancel to edit."):detail);
    if(reading){
        const Release *r=shown(row);
        sprintf(s,"%s %lu",r->name,r->version);
        font(12,bold,fg);label(12,79,s);
        bevel(10,90,349,266,paper,1);
        font(12,bold,ink);label(22,116,"About this release");
        font(12,0,ink);
        const char *p=r->notes;
        for(int y=141;*p&&y<304;y+=18){
            int n=strlen(p);
            if(n>42){n=42;while(n&&p[n]!=' ')n--;if(!n)n=42;}
            memcpy(s,p,n);s[n]=0;label(22,y,s);
            p+=n;while(*p==' ')p++;
        }
        sprintf(s,"%lu bytes in package. No restart required.",r->bytes);
        font(11,0,ink);label(22,335,s);return;
    }
    if(batchCount){paintProgress();return;}
    if(phase==Ready){
        if(history)strcpy(s,"In the Installed folder");
        else{
            unsigned long bytes=0;
            for(int i=0;i<count;i++)if(list[i]->selected)bytes+=shown(i)->bytes;
            sprintf(s,"%d selected, %lu K",selected(),(bytes+1023)/1024);
        }
        label(12,79,s);
    }
    packageList(12,95,345,145);
    packageHeading(12,95,211,history?"Application":"Install");
    packageHeading(223,95,68,"Version");
    packageHeading(291,95,66,"Size");
    if(canBrowseRows()&&count>managedPage.rows)pager(managedPage,firstRow(),count,ink);
    for(int i=firstRow();i<count&&i<firstRow()+managedPage.rows&&phase==Ready;i++){
        int y=pageRowY(managedPage,i);
        const Release *r=shown(i);
        /* Historical receipts need not belong to the releases array. Only
           managed identities get an application icon, never a package file. */
        packageIcon(45,y+4,applicationIcon(r->name));
        font(12,0,ink);
        clipped(68,y+17,150,(char *)r->name);
        sprintf(s,"%lu",r->version);label(230,y+17,s);
        sprintf(s,"%lu K",(r->bytes+1023)/1024);label(299,y+17,s);
        if(i==row)packageFocus(39,y,318,managedPage.height);
    }
    bevel(12,258,345,98,paper,1);
    font(12,bold,ink);
    if(phase==Ready&&count){
        Row *p=list[row];
        label(22,280,shown(row)->name);
        font(11,0,ink);
        label(22,305,shown(row)->summary);
        if(history&&p->previous)sprintf(s,"Roll back to version %lu.",p->previous->version);
        else if(history)strcpy(s,"No previous release available.");
        else if(confirm&&!p->selected)strcpy(s,"Unchecked. This item will stay as it is.");
        else if(p->current)sprintf(s,"Version %lu is installed. Keeps a backup.",p->current->version);
        else strcpy(s,"New install in the adjacent Installed folder.");
        label(22,326,s);
    }else{
        label(22,280,phase==Failed?"Check the local files":"Local applications");
        font(11,0,ink);
        label(22,305,phase==Failed?"Use a writable copy of the complete folder.":
              history?"No applications installed here.":"No updates available in this catalog.");
    }
}
int main(void){
    if(!LabBegin("SheepPkg",624,414,menu))return 1;
    for(int i=0;i<managedPage.rows;i++)if(!LabCheck(Box+i,"",16,pageRowY(managedPage,i)+2,21))return 1;
    if(!LabButton(Again,"Check Again",12,371,106)||
       !LabButton(Switch,"Installed",132,371,102)||
       !LabButton(Run,"Install",248,371,109)||
       !LabButton(Notes,"Release Notes",234,60,124))return 1;
    if(!panelControls())return 1;
    if(manualSetup()||!centerControls())return 1;
    manual=manualActions();
    loadPrefs();
    navigate(Discover);
    AEEventHandlerUPP handler=NewAEEventHandlerUPP(showSoftwareUpdate);
    if(!handler||AEInstallEventHandler('ShP1','sUpd',handler,0,false))return 1;
    LabRun((LabActions){paintPanel,command,click,key,idle});
    AERemoveEventHandler('ShP1','sUpd',handler,false);
    DisposeAEEventHandlerUPP(handler);
    manualClose();
    if(job.active)parcelEnd(&job,userCanceledErr);
    cleanup();
    return 0;
}
