#pragma once
#include <string.h>

/* Byte fields keep the preference independent of compiler alignment. */
enum { SearchCount=4 };
typedef struct {
    char signature[4];
    unsigned char channel,both;
    char name[32];
} Search;
static int validSearch(const Search *s){
    if(memcmp(s->signature,"ScS1",4)||s->channel>3||s->both>1)return 0;
    for(unsigned i=0;i<sizeof s->name;i++){
        unsigned char c=s->name[i];
        if(!c)return 1;
        if(c<32||c==127)return 0;
    }
    return 0;
}
static int sameSearch(const Search *a,const Search *b){
    return validSearch(a)&&validSearch(b)&&a->channel==b->channel&&
           a->both==b->both&&!strcmp(a->name,b->name);
}
