#pragma once
#include "Harbor.h"
#include "Effects.h"

enum { Width=620, Height=394, X0=12, Y0=46, Tile=24, BW=Cols*Tile, BH=Rows*Tile };
enum { Map, Instructions, Confirm };
static Voyage game,past[MaxShips+2];
static Voyage beforeVolley;
static const char *soundText(void){return soundMuted?"Sound off (M)":"Sound on (M)";}
static int best,depth,overlay,aimX,aimY,aiming,burstX,burstY;

static const char *notice;
static const char *phases[]={"Build","Cannons","Battle report","Dawn","Lights out"};
static int launchReady(void){
    return overlay==Map&&game.phase==Build&&game.placed==2;
}
static const char *liveNotice(void){
    if(overlay==Instructions)return "Click the chart to return.";
    if(overlay==Confirm)return "Press Escape to cancel.";
    if(incoming())return "Enemy ships are firing at the numbered targets.";
    return notice;
}
static const char *advanceText(void){
    if(overlay==Instructions)return "Back to map";
    if(overlay==Confirm)return "Start over";
    if(incoming())return "Skip volley";
    if(game.phase==Build)return "Fire cannons";
    if(game.phase==Signal)return game.cleared==game.count?"Secure harbor":"End turn";
    return game.phase==Report?"Next round":"Play again";
}
static int enabled(int id){
    if(id==Advance||id==ToggleSound)return 1;
    if(id==Guide||id==NewVoyage)return !overlay;
    if(overlay||game.phase>=Report)return 0;
    if(id==Undo)return depth>0;
    return id==Rotate&&game.phase==Build&&game.placed<2&&game.plan[game.placed]!=3;
}
static void start(unsigned seed){
    beginVoyage(&game,seed);
    depth=overlay=aiming=flash=0;
    aimX=8;aimY=3;
    notice="Click both west gaps to seal the walls. Ships fire at matching numbers.";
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
            notice=game.placed==2?"Both pieces placed. Fire cannons or Undo.":"Fit on grass or stone. Add at least one tile and keep the lights clear.";
        else notice=game.cleared==game.count?"Fleet sunk! Choose Secure harbor to score unused shots.":
                    !game.shots?"Out of shots. End turn or undo your last shot.":"Aim at water within one square of a ship.";
        return;
    }
    if(depth<(int)(sizeof past/sizeof past[0]))past[depth++]=before;
    aiming=0;
    beginEffect(game.phase==Signal?CannonFX:MasonryFX);
    if(game.phase==Signal){
        burstX=x;burstY=y;
        notice=game.cleared==game.count?"Fleet sunk! Choose Secure harbor to score unused shots.":
               !game.shots?"Out of shots. End turn or undo your last shot.":"Each ship in the blast takes a hit. Smoke means one hit left.";
    }else if(game.placed==2)
        notice="Ready to fire. Choose Fire cannons or Undo.";
    else notice="One piece left. Rotate with R. A sealed light earns one extra shot.";
}
static void act(int id,unsigned seed){
    if(!enabled(id))return;
    if(id==ToggleSound){soundMuted=!soundMuted;return;}
    if(id==Advance&&overlay==Map&&incoming()){flash=0;return;}
    flash=0;
    if(id==Guide){overlay=Instructions;return;}
    if(id==NewVoyage&&game.phase<Won){overlay=Confirm;return;}
    if(id==Undo){
        game=past[--depth];
        if(game.phase==Signal)notice="Shot undone. Aim at another target.";
        else if(game.phase==Build&&game.placed==2)notice="Returned to build. Fire cannons or undo a piece.";
        else notice="Undone. Try a different position.";
        return;
    }
    if(id==Rotate){game.turn=(game.turn+1)%4;notice="Click to build. New blocks may overlap existing stone.";return;}
    if(overlay==Instructions){overlay=Map;return;}
    if(overlay==Confirm||game.phase>=Won){start(seed);return;}
    if(game.phase==Build){
        if(depth<(int)(sizeof past/sizeof past[0]))past[depth++]=game;
    }else depth=0;
    if(game.phase==Signal){beforeVolley=game;if(game.cleared<game.count)beginEffect(VolleyFX);}
    nextPhase(&game);
    if(game.phase>=Won&&game.score>best)best=game.score;
    aimX=game.phase==Signal?game.fleet[0].pos.x:8;
    aimY=game.phase==Signal?game.fleet[0].pos.y:3;
    aiming=0;
    if(game.phase==Build&&game.roundNo>=4)notice="Red sails take two hits. You get one extra shot this round.";
    else if(game.phase==Build)notice="Repair the gaps. Ship numbers match their targets.";
    else if(game.phase==Signal)notice="Fire at ships. End turn lets survivors shoot at the walls.";
    else if(game.phase==Report)notice=game.damage?"An exposed light costs one fuel. Repair its ring next round.":"Both lights held! Next round brings fresh stone.";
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
    if(c=='m'||c=='M'){act(ToggleSound,seed);return;}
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
