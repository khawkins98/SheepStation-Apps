#pragma once
/* Store no audio or score contents. Each entry is one absolute MacRoman HFS
   path. Version and creator checks keep unrelated Preferences files intact. */
typedef struct {
 char magic[4];
 unsigned char stay;
 char paths[3][256];
} CuePreferences;
static CuePreferences prefs={{'C','u','0','1'},0,{{0}}};

static int preferenceFile(FSSpec *f,int create){
 short vol;LONGINT dir;Str255 name;FInfo info;
 LabPString(name,"CueSheet Preferences");
 if(FindFolder(kOnSystemDisk,kPreferencesFolderType,create,&vol,&dir))return 0;
 OSErr e=FSMakeFSSpec(vol,dir,name,f);
 if(e==fnfErr&&create)return !FSpCreate(f,'CuSh','pref',smSystemScript);
 return !e&&!FSpGetFInfo(f,&info)&&info.fdCreator=='CuSh'&&info.fdType=='pref';
}
static void readPreferences(void){
 FSSpec f;short ref;CuePreferences p;
 if(!preferenceFile(&f,0)||FSpOpenDF(&f,fsRdPerm,&ref))return;
 OSErr e=readExact(ref,&p,sizeof p);FSClose(ref);
 if(e||memcmp(p.magic,prefs.magic,4)||p.stay>1)return;
 for(int i=0;i<3;i++)if(!memchr(p.paths[i],0,256))return;
 prefs=p;
}
static int writePreferences(void){
 FSSpec f;short ref;LONGINT n=sizeof prefs;
 if(!preferenceFile(&f,1)||FSpOpenDF(&f,fsWrPerm,&ref))return 0;
 OSErr e=FSWrite(ref,&n,&prefs);
 if(!e&&n==sizeof prefs)e=SetEOF(ref,n);
 return !FSClose(ref)&&!e&&n==sizeof prefs;
}
static void labelRecent(void){
 for(int i=0;i<3;i++){
  const char *leaf=strrchr(prefs.paths[i],':');
  char title[68];
  snprintf(title,sizeof title,"Recent %d: %.50s",i+1,leaf?leaf+1:"(empty)");
  LabRenameCommand(Recent1+i,title);
 }
}
static void remember(FSSpec *f){
 char path[256];
 if(!pathFor(f,path))return;
 int i=0;
 while(i<2&&strcmp(path,prefs.paths[i]))i++;
 while(i>0){strcpy(prefs.paths[i],prefs.paths[i-1]);i--;}
 strcpy(prefs.paths[0],path);labelRecent();
 if(!writePreferences())msg("Recent scores will only be remembered this session.");
}
