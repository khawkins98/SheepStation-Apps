#pragma once
/* Compare the last occupant of each visible slot after sorting. A process
   that leaves can move every row below it, even with no new readings. */
static int rowChanged(const Row *before,const Row *after){
 return before->psn.highLongOfPSN!=after->psn.highLongOfPSN ||
        before->psn.lowLongOfPSN!=after->psn.lowLongOfPSN ||
        strcmp(before->name,after->name) ||
        before->size!=after->size || before->free!=after->free ||
        before->active!=after->active;
}

static unsigned long largestPartition(const Row *list,int length){
 unsigned long largest=0;
 for(int i=0;i<length;i++)if(list[i].size>largest)largest=list[i].size;
 return largest;
}

static void refreshReadings(const Row *old,int visible,unsigned long scale){
 /* The bar denominator includes offscreen processes. A scale change
    affects even a visible row whose own numbers did not change. */
 if(scale!=largestPartition(rows,count)){
  LabRefresh();
  return;
 }
 LabInvalidate(0,44,W,29);
 LabInvalidate(0,96+Page*23,W,H-(96+Page*23));
 for(int j=0;j<Page;j++){
  int was=j<visible,now=top+j<count;
  if(was!=now || (now && rowChanged(old+j,rows+top+j)))
   LabInvalidate(15,96+j*23,W-54,23);
 }
}
