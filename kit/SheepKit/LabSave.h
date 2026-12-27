#ifndef SHEEP_LAB_SAVE_H
#define SHEEP_LAB_SAVE_H
#include <Multiverse.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Multiversal declares the leading fields only. Apple Navigation.h reserves
   the tail for extensions. NavigationLib writes full records even on cancel. */
pascal OSErr NavGetDefaultDialogOptions(NavDialogOptions *);
typedef union { NavDialogOptions api; unsigned char storage[2048]; } LabOptions;
typedef union { NavReplyRecord api; unsigned char storage[256]; } LabReply;
/* Check every Navigation caller, including C++ and indirect users. */
#include <stddef.h>
#ifdef __cplusplus
#define LAB_ABI_ASSERT static_assert
#else
#define LAB_ABI_ASSERT _Static_assert
#endif
LAB_ABI_ASSERT(sizeof(Point)==4 && offsetof(Point,h)==2,"Point layout");
LAB_ABI_ASSERT(sizeof(LabOptions)==2048 && sizeof(LabReply)==256,"Navigation storage");
LAB_ABI_ASSERT(offsetof(NavDialogOptions,dialogOptionFlags)==2 &&
               offsetof(NavDialogOptions,windowTitle)==266 &&
               offsetof(NavDialogOptions,savedFileName)==1034 &&
               offsetof(NavDialogOptions,popupExtension)==1550,"Options layout");
LAB_ABI_ASSERT(offsetof(NavReplyRecord,validRecord)==2 &&
               offsetof(NavReplyRecord,selection)==6 &&
               offsetof(NavReplyRecord,keyScript)==14 &&
               offsetof(NavReplyRecord,fileTranslation)==16,"Reply layout");
#undef LAB_ABI_ASSERT
static void LabPString(Str255 dst,const char *s){
 size_t n=strlen(s);if(n>255)n=255;dst[0]=(unsigned char)n;memcpy(dst+1,s,n);
}
static OSErr LabSelection(LabReply *reply,FSSpec *file){
 AEKeyword key; DescType type; int32_t n=0;
 OSErr e=AEGetNthPtr(&reply->api.selection,1,typeFSS,&key,&type,file,sizeof(*file),&n);
 if(!e && (type!=typeFSS || n!=sizeof(*file)))return paramErr;
 return e;
}
static inline OSErr LabSaveBytes(const char *suggestedName,const void *text,LONGINT length,OSType creator,OSType kind,FSSpec *saved){
 LabOptions options; LabReply reply; FSSpec file; GrafPtr port;
 OSErr e; int16_t ref; LONGINT n=length;
 memset(&reply,0,sizeof(reply));memset(&options,0,sizeof(options));
 e=NavGetDefaultDialogOptions(&options.api);if(e)return e;
 LabPString(options.api.savedFileName,suggestedName);
 LabPString(options.api.windowTitle,saved?"Save a copy":"Save report");
 GetPort(&port);
 e=NavPutFile(NULL,&reply.api,&options.api,NULL,kind,creator,NULL);
 SetPort(port);
 if(e)return e;
 if(!reply.api.validRecord)e=userCanceledErr;
 else if(reply.api.replacing)e=dupFNErr;
 else e=LabSelection(&reply,&file);
 /* Create first. A competing writer or an existing file must never be truncated. */
 if(!e)e=FSpCreate(&file,creator,kind,smSystemScript);
 if(!e){
  e=FSpOpenDF(&file,fsWrPerm,&ref);
  if(!e){
   OSErr closeError;
   e=FSWrite(ref,&n,text);
   if(!e && n!=length)e=ioErr;
   closeError=FSClose(ref);if(!e)e=closeError;
  }
  if(e)FSpDelete(&file);
  else e=NavCompleteSave(&reply.api,0);
 }
 if(!e&&saved)*saved=file;
 NavDisposeReply(&reply.api);
 return e;
}
static inline OSErr LabSaveDocument(const char *suggestedName,const char *text,OSType creator,OSType kind,FSSpec *saved){
 return LabSaveBytes(suggestedName,text,(LONGINT)strlen(text),creator,kind,saved);
}
static inline OSErr LabSaveText(const char *suggestedName,const char *text){
 return LabSaveDocument(suggestedName,text,'ttxt','TEXT',NULL);
}
#ifdef __cplusplus
}
#endif
#endif
