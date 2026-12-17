#include "Overview.h"
#include <assert.h>

int main(void){
 OverviewDoc docs[OverviewMax]={{0x01020304,"Paper"},{42,"Notes"}},read[OverviewMax];
 unsigned char packet[OverviewBytes]={0};
 assert(overviewPack(packet,docs,0)==1&&overviewRead(read,packet,1)==0);
 size_t n=overviewPack(packet,docs,2);
 assert(n==21&&!memcmp(packet,"\002\001\002\003\004\005Paper",11));
 assert(overviewRead(read,packet,n)==2&&read[0].id==docs[0].id);
 assert(!strcmp(read[1].title,"Notes"));
 for(size_t i=0;i<n;i++)assert(overviewRead(read,packet,i)<0);
 assert(overviewRead(read,packet,n+1)<0);
 packet[6]=0;assert(overviewRead(read,packet,n)<0);
 packet[6]='P';packet[5]=64;assert(overviewRead(read,packet,n)<0);
 packet[5]=5;memcpy(packet+11,packet+1,4);assert(overviewRead(read,packet,n)<0);
 docs[1].id=docs[0].id;assert(!overviewPack(packet,docs,2));
 for(int i=0;i<OverviewMax;i++){
  docs[i].id=i+1;memset(docs[i].title,'a',OverviewTitle);docs[i].title[OverviewTitle]=0;
 }
 assert(overviewPack(packet,docs,OverviewMax)==OverviewBytes);
 assert(overviewRead(read,packet,OverviewBytes)==OverviewMax);
 docs[0].title[OverviewTitle]='x';assert(!overviewPack(packet,docs,1));
 docs[0].title[OverviewTitle]=0;docs[0].id=0;assert(!overviewPack(packet,docs,1));
 packet[0]++;assert(overviewRead(read,packet,OverviewBytes)<0);
 OverviewGrant grant={0};
 assert(!grant.active&&overviewGrant(&grant)==1);
 uint32_t old=grant.active;
 overviewRevoke(&grant);assert(!grant.active);
 assert(overviewGrant(&grant)&&grant.active!=old);
 overviewRevoke(&grant);grant.last=UINT32_MAX-1;
 assert(overviewGrant(&grant)==UINT32_MAX);
 overviewRevoke(&grant);assert(!overviewGrant(&grant)&&!grant.active);
 return 0;
}
