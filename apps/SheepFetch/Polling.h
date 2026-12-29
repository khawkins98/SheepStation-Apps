/* One bounded network step. The caller retains cancellation and file ownership. */
static OSStatus pollURL(int *complete){
 *complete=0;
 if(TickCount()-last>900||TickCount()-began>7200)return Timeout;
 client.idle();
 OSStatus e=client.state(ref,&state),remote=0;Size available=0;
 if(!e)e=client.error(ref,&remote);
 if(!e&&remote)e=remote;
 if(!e&&state==kURLErrorOccurredState)e=Network;
 if(!e)e=client.available(ref,&available);
 if(e)return e;
 /* A final zero-length borrowed buffer can hold the data-available state
    even when the reported byte count is zero. Consume and release it too.
    Connecting/idle states need not have a buffer; terminal states with no
    queued bytes must not be asked for another one. */
 if(available>0||state==kURLDataAvailableState){
  void *data=NULL;Size n=0;e=client.buffer(ref,&data,&n);
  if(!e){
   if(n<0||(n>0&&!data)||(uint32_t)n>items[sel].size-rows[sel].bytes)e=WrongSize;
   else if(n>0){
    e=writeExact(file,data,n);
    if(!e){digestAdd(&digest,data,n);rows[sel].bytes+=n;last=TickCount();}
   }
   if(data){OSStatus release=client.release(ref,data);if(!e)e=release;}
  }
  if(e)return e;
  /* Releasing the last buffer can change both state and error detail. */
  e=client.state(ref,&state);
  if(!e)e=client.error(ref,&remote);
  if(!e&&remote)e=remote;
  if(!e&&state==kURLErrorOccurredState)e=Network;
  if(!e)e=client.available(ref,&available);
  if(e)return e;
 }
 *complete=available==0&&(state==kURLCompletedState||state==kURLTransactionCompleteState);
 return 0;
}
