#pragma once
/* Recheck before another turn, including Stop and Quit. A stale folder ID
   on a remounted disk cannot authorize deleting a file at the old path. */
static OSErr continueTransfer(Transfer *t,int sourceCurrent,int destinationCurrent,int cancel){
 if(!destinationCurrent){
  if(t->created){t->created=0;t->cleanup=ChangedFolder;}
  return finishTransfer(t,ChangedFolder);
 }
 if(cancel)return finishTransfer(t,userCanceledErr);
 if(!sourceCurrent)return finishTransfer(t,ChangedFolder);
 return stepTransfer(t);
}
