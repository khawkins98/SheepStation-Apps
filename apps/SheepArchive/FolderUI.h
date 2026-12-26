#pragma once
static void treeComplete(OSErr e){
 if(piece.active)parcelEnd(&piece,e);
 treeView=!e&&treeMode==InspectTree;
 if(e){
  if(e==TooLarge)strcpy(message,"Split the source. Limit 128 entries including root, 16 levels.");
  else if(e==InsideSource)strcpy(message,"Choose a Target outside Source.");
  else if(e==dupFNErr)strcpy(message,"Name in use. Choose another Target.");
  else if(e==userCanceledErr)strcpy(message,"Stopped. Start again when ready.");
  else if(e==ChangedFolder||e==SourceChanged)strcpy(message,"Folder changed. Choose Source and Target again.");
  else if(e==BadParcel||e==BadDigest||e==fnfErr||e==eofErr)
   strcpy(message,treeMode==PackTree?"Check names and refresh Source.":"Missing or damaged parts. Get a fresh copy.");
  else writeError(e,0);
  if(stage.id){
   char detail[160];strcpy(detail,message);
   snprintf(message,sizeof message,"Check %s. %.105s",stageName,detail);
  }
 }else if(treeView){
  treeTop=0;strcpy(message,"Verified. Review all items, then File > Restore Folder or Refresh to exit.");
 }else sprintf(message,"%s %.*s in Target. %d entries including root.",
    treeMode==PackTree?"Packed":"Restored",output.name[0],output.name+1,tree.count);
 treeMode=0;stage.id=0;controls();
}
static unsigned treeIdle(void){
 OSErr e=slot<tree.count?treeStep():0;
 if(e||slot>=tree.count){treeComplete(e?e:finishTree());return 30;}
 sprintf(message,"%s item %d of %d. Stop leaves an incomplete copy only if writing.",
         treeMode==PackTree?"Packing":treeMode==InspectTree?"Checking":"Restoring",slot+1,tree.count);
 LabInvalidate(12,51,W-24,23);return 1;
}
static void treeAction(int id){
 if(treeMode){if(id==Stop)treeComplete(userCanceledErr);return;}
 if(treeView){
  if(id==Scroll){treeTop=LabValue(Scroll);LabRefresh();return;}
  if(id==To){chooseTarget();controls();return;}
  if(id==Refresh){treeView=0;forgetResult();scan(NULL);controls();return;}
  if(id!=RestoreTree)return;
 }else if(id!=PackTree&&id!=InspectTree)return;
 if(id!=InspectTree&&!target.folder.id&&!chooseTarget()){controls();return;}
 treeView=0;forgetResult();treeMode=id;
 OSErr e=treeBegin(id);
 if(e)treeComplete(e);
 else{strcpy(message,"Checking folder...");controls();}
}
