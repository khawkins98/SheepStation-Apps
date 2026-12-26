#pragma once
/* All fields are bytes. Slot zero is the root. Parent slots strictly
   precede children so no path from disk is ever passed to File Manager. */
enum { TreeLimit=128,TreeDepth=16,TooLarge=-31940,InsideSource=-31941 };
typedef struct {unsigned char parent,dir,name[32],hash[32];} TreeNode;
typedef struct {
 unsigned char magic[8],count;
 TreeNode nodes[TreeLimit];
 unsigned char hash[32];
} TreeIndex;
static void treeHash(TreeIndex *t,unsigned char *out){
 Digest d;digestInit(&d);
 digestAdd(&d,(unsigned char *)t,sizeof *t-32);
 digestEnd(&d,out);
}
static OSErr validateTree(TreeIndex *t){
 unsigned char hash[32],depth[TreeLimit]={0};
 treeHash(t,hash);
 if(memcmp(hash,t->hash,32))return BadDigest;
 if(memcmp(t->magic,"SHEEPT01",8)||!t->count||t->count>TreeLimit||
    !t->nodes[0].dir||t->nodes[0].parent)return BadParcel;
 for(int i=0;i<t->count;i++){
  TreeNode *n=t->nodes+i;
  if(n->dir>1||!validLeaf(n->name))return BadParcel;
  if(!i)continue;
  if(n->parent>=i||!t->nodes[n->parent].dir)return BadParcel;
  depth[i]=depth[n->parent]+1;
  if(depth[i]>TreeDepth)return TooLarge;
  for(int j=1;j<i;j++){
   TreeNode *p=t->nodes+j;
   /* HFS folds case but keeps diacritics distinct. Use the same rule
      on the source inventory and on a received index. */
   if(p->parent==n->parent&&EqualString(n->name,p->name,false,true))return BadParcel;
  }
 }
 return noErr;
}
