#pragma once
#include "Harbor.h"
#include "Cannon.h"

enum { Width=620, Height=394, X0=12, Y0=46, Tile=24, BW=Cols*Tile, BH=Rows*Tile };
enum { Map, Instructions, Confirm };
static Voyage game,past[MaxSqualls+2];
static unsigned shotNumber;
static int shotMuted;
static const char *soundText(void){return shotMuted?"Sound off (M)":"Sound on (M)";}
static int best,depth,overlay,aimX,aimY,aiming,flash,burstX,burstY;
static void animateShot(unsigned ticks){flash=ticks<ShotTicks?(int)ticks+1:0;}
static const char *notice;
static const char *phases[]={"Build","Signal","Tide report","Dawn","Lights out"};
static const char *advanceText(void){
    if(overlay==Instructions)return "Back to map";
    if(overlay==Confirm)return "Start over";
    if(game.phase==Build)return "Launch flares";
    if(game.phase==Signal)return "Take tide";
    return game.phase==Report?"Next tide":"Play again";
}
static int enabled(int id){
    if(id==Advance||id==ToggleSound)return 1;
    if(id==Guide||id==NewVoyage)return !overlay;
    if(overlay||game.phase>=Report)return 0;
    if(id==Undo)return depth>0;
    return id==Rotate&&game.phase==Build&&game.placed<2;
}
static void start(unsigned seed){
    beginVoyage(&game,seed);
    depth=overlay=aiming=flash=0;
    aimX=8;aimY=3;
    notice="Close the two west gaps. Click a gap to lay stone. Overlap is allowed.";
}
static void aim(int x,int y){
    aiming=inside(x,y)&&game.phase<Report&&!overlay;
    if(aiming){aimX=x;aimY=y;}
}
static void selectCell(int x,int y){
    if(overlay||game.phase>=Report||!inside(x,y))return;
    aim(x,y);
    Voyage before=game;
    if(!playAt(&game,x,y)){
        if(game.phase==Build)
            notice=game.placed==2?"Both pieces placed. Launch flares or Undo.":"Fit on grass or stone. Add at least one tile and keep the lights clear.";
        else notice=!game.shots||game.cleared==game.count?"Choose Take tide to see the result.":"Aim at water within one square of a storm.";
        return;
    }
    past[depth++]=before;
    aiming=0;
    if(game.phase==Signal){
        burstX=x;burstY=y;shotNumber++;animateShot(0);
        notice=game.cleared==game.count?"Clear sky! Take tide to bank unused flares.":
               !game.shots?"Out of flares. Take tide or undo your last shot.":"A flare clears every cloud inside its 3 by 3 square.";
    }else if(game.placed==2)
        notice="Time to signal. Choose Launch flares or Undo.";
    else notice="One piece left. Rotate with R. A sealed light earns one extra flare.";
}
static void act(int id,unsigned seed){
    if(!enabled(id))return;
    if(id==ToggleSound){shotMuted=!shotMuted;return;}
    flash=0;
    if(id==Guide){overlay=Instructions;return;}
    if(id==NewVoyage&&game.phase<Won){overlay=Confirm;return;}
    if(id==Undo){game=past[--depth];notice="Undone. Try a different position.";return;}
    if(id==Rotate){game.turn=(game.turn+1)%4;notice="Click to build. New blocks may overlap existing stone.";return;}
    if(overlay==Instructions){overlay=Map;return;}
    if(overlay==Confirm||game.phase>=Won){start(seed);return;}
    if(game.phase==Build)past[depth++]=game;
    else depth=0;
    nextPhase(&game);
    if(game.phase>=Won&&game.score>best)best=game.score;
    aimX=game.phase==Signal?game.squall[0].cloud.x:8;
    aimY=game.phase==Signal?game.squall[0].cloud.y:3;
    aiming=0;
    if(game.phase==Build)notice="Repair the gaps. Match cloud numbers to red strike marks.";
    else if(game.phase==Signal)notice="Click the sea to fire. Catch several clouds in one square.";
    else if(game.phase==Report)notice=game.damage?"Water reached a light. Repair its ring next tide.":"Both lights held! Next tide brings fresh stone.";
    else notice=game.phase==Won?"Dawn breaks over the harbor. You kept the coast safe!":"The last lamp went dark. Play again to rebuild the harbor.";
}
static void point(int x,int y){
    if(overlay){
        if(overlay==Confirm&&x>=X0&&x<X0+BW&&y>=Y0&&y<Y0+BH)overlay=Map;
        else if(overlay==Instructions)overlay=Map;
        return;
    }
    if(x>=X0&&x<X0+BW&&y>=Y0&&y<Y0+BH)selectCell((x-X0)/Tile,(y-Y0)/Tile);
}
static void keyPress(int c,unsigned seed){
    if(c==109||c==77){act(ToggleSound,seed);return;}
    if(c==27){overlay=Map;aiming=0;return;}
    if(c==13||c==3){act(Advance,seed);return;}
    if(overlay)return;
    if(c=='r'||c=='R')act(Rotate,seed);
    if(c=='z'||c=='Z')act(Undo,seed);
    if(c=='?')act(Guide,seed);
    if(c==' ')selectCell(aimX,aimY);
    if(c>=28&&c<=31){
        int x=aimX+(c==29)-(c==28),y=aimY+(c==31)-(c==30);
        if(inside(x,y))aim(x,y);
    }
}
