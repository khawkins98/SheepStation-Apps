#pragma once

/* Keep the exact install order until the next review. fail() discards the
   editable list, but the stopped batch must still identify the last item.
   A check walks every release, including the two practice packages. */
static Row *batch[Count];
static int batchCount,checkingFiles,batchFirst;

static int turnBatch(int direction){
    if(!batchCount||busy())return 0;
    int next=batchFirst+direction*managedPage.rows;
    if(next>=0&&next<batchCount){
        batchFirst=next;
        LabRefresh();
    }
    return 1;
}

static short applicationIcon(const char *name){
    for(int j=0;j<Apps;j++)
        if(!strcmp(releases[FirstOffer+j].name,name))return 130+j;
    return 128;
}

static void paintProgress(void){
    int cursor=checkingFiles?indexNext:completed;
    int first=cursor>1?cursor-1:0;
    char line[96];
    if(first+managedPage.rows>batchCount)first=batchCount-managedPage.rows;
    if(first<0)first=0;
    if(!busy())first=batchFirst;
    snprintf(line,sizeof line,"%d of %d %s",cursor,batchCount,checkingFiles?"packages checked":"applications installed");
    font(11,0,LabText());label(12,79,line);
    packageList(12,95,345,145);
    packageHeading(12,95,186,"Application");
    packageHeading(198,95,60,"Version");
    packageHeading(258,95,99,"Status");
    for(int i=first;i<batchCount&&i<first+managedPage.rows;i++){
        const Release *r=checkingFiles?releases+i:batch[i]->offer;
        int y=pageRowY(managedPage,i-first);
        packageIcon(20,y+4,applicationIcon(r->name));
        font(11,0,ink);clipped(42,y+17,150,(char *)r->name);
        snprintf(line,sizeof line,"%lu",r->version);label(208,y+17,line);
        font(11,i==cursor?bold:0,ink);
        label(265,y+17,i<cursor?(checkingFiles?"Checked":"Installed"):
              i>cursor?(busy()?"Waiting":"Skipped"):
              phase==Cancelled?"Cancelled":phase==Failed?"Stopped":
              checkingFiles?"Checking":"Installing");
    }
    if(!busy()&&batchCount>managedPage.rows)pager(managedPage,first,batchCount,ink);
    bevel(12,258,345,98,paper,1);
    if(cursor==batchCount){
        font(12,bold,ink);label(22,280,"All applications are up to date.");
        font(11,0,ink);label(22,305,"This list shows the last batch.");
        label(22,326,"Choose Installed to see all applications.");
        return;
    }
    const Release *r=checkingFiles?releases+cursor:batch[cursor]->offer;
    font(12,bold,ink);clipped(22,280,323,(char *)r->leaf);
    font(11,0,ink);
    if(phase==Failed){
        label(22,305,checkingFiles?"Check the matching file in Packages.":"Check the package and destination in Finder.");
        label(22,326,"Check Again verifies the complete catalog.");
    }else if(phase==Cancelled){
        label(22,305,checkingFiles?"No applications were installed.":"Completed installs are kept.");
        label(22,326,"Choose Check Again to see remaining updates.");
    }else{
        label(22,305,checkingFiles?"Checking package contents and both forks.":"Installing in the adjacent Installed folder.");
        label(22,326,checkingFiles?"Checking does not install software.":"Cancel leaves completed installs in place.");
    }
}
