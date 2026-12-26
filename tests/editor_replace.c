#include <assert.h>
#include "../apps/SheepEdit/Replace.h"

int main(void){
 static char result[DocCap+1],big[DocCap+1];
 assert(replaceMatches(result,"aaAaa","aa","aaa")==2);
 assert(!strcmp(result,"aaaAaaa"));
 assert(replaceMatches(result,"ababa","aba","")==1&&!strcmp(result,"ba"));
 assert(replaceMatches(result,"ababa","x","y")==0);
 assert(replaceMatches(result,"aa","","x")==0);
 memset(big,'a',DocCap);
 assert(replaceMatches(result,big,"a","b")==DocCap);
 assert(replaceMatches(result,big,"a","aa")<0);
 big[RowCap-1]=0;
 assert(replaceMatches(result,big,"a","\r")==RowCap-1);
 assert(replaceMatches(result,big,"a","\r\r")<0);
}
