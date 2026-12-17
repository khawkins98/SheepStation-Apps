#pragma once

/* QuickDraw rectangles exclude their right and bottom edges. Keep this
   geometry independent of Toolbox types so host tests exercise the same
   code as the PowerPC mouse and keyboard handlers. */
enum { PageButtonWidth=76, PageButtonHeight=21 };
typedef struct {
    int x,y,width,height,rows;
    int barX,barY,barWidth;
} ListPage;

static inline int pageStart(ListPage p,int row){
    return row/p.rows*p.rows;
}
static inline int pageRowY(ListPage p,int row){
    return p.y+(row%p.rows)*p.height;
}
static inline int pageNextX(ListPage p){
    return p.barX+p.barWidth-PageButtonWidth;
}
/* Returns a focus index, never a request to check or install a row. */
static inline int pageHit(ListPage p,int x,int y,int first,int count){
    if(first<0||first>=count||first%p.rows)return -1;
    if(x>=p.x&&x<p.x+p.width&&y>=p.y&&y<p.y+p.height*p.rows){
        int row=first+(y-p.y)/p.height;
        return row<count?row:-1;
    }
    if(y>=p.barY&&y<p.barY+PageButtonHeight){
        if(x>=p.barX&&x<p.barX+PageButtonWidth&&first)return first-p.rows;
        if(x>=pageNextX(p)&&x<p.barX+p.barWidth&&first+p.rows<count)return first+p.rows;
    }
    return -1;
}
