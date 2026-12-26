#include <assert.h>
#include <stdio.h>
#include "../apps/SheepCommander/Comparison.h"

#include "../apps/SheepCommander/Actions.h"

static void selection(void){
 Entry rows[]={{.name="A"},{.name="B",.dir=8},{.name="C"},{.name="D"}};
 Group g;
 single(&g,0);
 int row=selectFile(&g,rows,0,3,1,0);
 assert(row==3&&g.count==3&&g.mark[0]&&!g.mark[1]&&g.mark[2]&&g.mark[3]);
 row=selectFile(&g,rows,row,2,1,0);
 assert(row==2&&g.count==2&&!g.mark[3]);
 row=selectFile(&g,rows,row,3,0,1);
 assert(row==3&&g.count==3);
 row=selectFile(&g,rows,row,3,0,1);
 assert(row==0&&g.count==2&&g.mark[row]);
 row=selectFile(&g,rows,row,0,0,1);
 assert(row==2&&!g.count&&g.anchor==2);
 row=selectFile(&g,rows,row,1,0,1);
 assert(row==1&&!g.count);
 assert(legalName("Hello there")&&legalName("1234567890123456789012345678901"));
 assert(!legalName("")&&!legalName(" x")&&!legalName("x ")&&!legalName("Disk:file"));
 assert(!legalName("12345678901234567890123456789012")&&!legalName("X\r"));
}

int main(void){
 selection();
 Entry rows[]={{.name="Editor"},{.name="Index",.d=3,.r=12,.file=31,.modified=20},
               {.name="Notes"},{.name="Take 01"}};
 assert(scoutResult(rows,4,"Index",31)==rows+1);
 assert(!scoutResult(rows,4,"Missing",31));
 assert(!scoutResult(rows,4,"Index",32));
 assert(!scoutResult(rows,4,"Editor",0));
 rows[1].dir=31;
 assert(!scoutResult(rows,4,"Index",31));
 rows[1].dir=0;
 assert(findEntry(rows,0,"Editor")==NULL);
 assert(findEntry(rows,4,"editor")==NULL);
 assert(findEntry(rows,4,"")==NULL);
 assert(findEntry(rows,4,"Take 02")==NULL);
 for(int i=0;i<4;i++)assert(findEntry(rows,4,rows[i].name)==&rows[i]);
 Entry a=rows[1],b=a;
 assert(comparison(&a,NULL,1)==OffList);
 assert(comparison(&a,NULL,0)==OnlyHere);
 a.check=NameTaken;
 assert(comparison(&a,NULL,0)==NameTaken);
 assert(!strcmp(comparisonLabel(NameTaken),"In use"));
 assert(comparison(&a,NULL,1)==OffList);
 assert(comparison(&a,&b,0)==Unchecked);
 a.check=Unchecked;
 assert(comparison(&a,&b,0)==Unchecked);
 assert(!strcmp(comparisonLabel(comparison(&a,&b,0)),"Sizes"));
 for(Comparison c=CheckedEqual;c<=InfoMismatch;c++){
  a.check=c;
  assert(comparison(&a,&b,0)==Unchecked);
  b.check=c;
  assert(comparison(&a,&b,0)==c);
  assert(comparison(&b,&a,1)==c);
  assert(strcmp(comparisonLabel(c),"Sizes"));
  b.check=Unchecked;
 }
 a.check=b.check=CheckedEqual;
 assert(sameSnapshot(&a,&b));
 b.flags=256;
 assert(sameSnapshot(&a,&b));
 b.flags=1;assert(!sameSnapshot(&a,&b));
 b=a;b.creator++;assert(!sameSnapshot(&a,&b));
 b=a;b.type++;assert(!sameSnapshot(&a,&b));
 b=a;b.modified++;assert(!sameSnapshot(&a,&b));
 b=a;b.file++;assert(!sameSnapshot(&a,&b));
 b=a;b.r++;
 assert(!sameSnapshot(&a,&b)&&comparison(&a,&b,0)==LengthMismatch);
 b=a;b.d++;b.r--;
 assert(!sameSnapshot(&a,&b)&&comparison(&a,&b,0)==LengthMismatch);
 b=a;b.dir=12;
 assert(!sameSnapshot(&a,&b)&&comparison(&a,&b,0)==KindMismatch);
 a.dir=42;
 assert(comparison(&a,&b,0)==BothFolders);
 puts("Commander comparison, two-sided evidence and catalog identity passed");
 return 0;
}
