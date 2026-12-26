#include <assert.h>
#include <stdio.h>
#include "../apps/HarborWatch/Watch.h"

static void controls(void){
    makeShot();
    int boom=0,splash=0;
    for(int i=0;i<ShotFrames;i++){
        assert(shotPCM[2*i]==shotPCM[2*i+1]);
        if(i<ShotRate*FlightTicks/60)boom+=magnitude(shotPCM[2*i]);
        else splash+=magnitude(shotPCM[2*i]);
    }
    assert(boom>splash&&splash>0&&shotPCM[2*ShotFrames-1]==0);
    start(1);
    keyPress('m',1);
    assert(*soundText()&&shotMuted);
    act(ToggleSound,1);
    assert(!shotMuted);
    assert(*advanceText()&&!enabled(Undo));
    keyPress('?',1);
    assert(overlay==Instructions&&!enabled(Rotate));
    point(30,60);
    assert(overlay==Map);
    keyPress('r',1);
    assert(game.turn==1);
    for(int i=0;i<3;i++)keyPress('R',1);
    keyPress(' ',1);
    assert(game.lit[0]&&game.placed==1);
    point(X0+11*Tile,Y0+9*Tile);
    assert(game.lit[1]&&!enabled(Rotate));
    keyPress(13,1);
    keyPress(' ',1);
    assert(flash&&game.score>0&&game.shots==2);
    assert(shotNumber==1);
    selectCell(10,3);
    assert(shotNumber==1);
    animateShot(FlightTicks);
    assert(flash==FlightTicks+1);
    animateShot(ShotTicks);
    assert(!flash);
    keyPress('z',1);
    assert(!flash&&game.score==0&&game.shots==3);
    keyPress('z',1);
    assert(game.phase==Build&&game.placed==2);
    act(NewVoyage,2);
    assert(overlay==Confirm);
    keyPress(27,2);
    assert(overlay==Map&&game.placed==2);
    act(Advance,1);
    act(Advance,1);
    assert(!enabled(Undo)&&game.phase==Report);
    act(Advance,1);
    assert(!enabled(Undo)&&game.tide==2);
}

int main(void){
    controls();
    Voyage v;
    beginVoyage(&v,1);
    assert(!v.lit[0]&&!v.lit[1]);
    assert(!playAt(&v,10,3)&&!playAt(&v,1,1)&&!playAt(&v,8,0));
    assert(playAt(&v,8,3)&&v.lit[0]&&!v.lit[1]);
    assert(playAt(&v,11,9)&&v.lit[1]&&!playAt(&v,15,2));
    nextPhase(&v);
    assert(v.shots==3&&!playAt(&v,10,3));
    for(int i=0;i<v.count;i++)if(v.squall[i].active)
        assert(playAt(&v,v.squall[i].cloud.x,v.squall[i].cloud.y));
    nextPhase(&v);
    assert(v.life==Lives&&v.phase==Report&&v.damage==0);
    beginVoyage(&v,5);
    while(v.phase!=Lost&&v.phase!=Won)nextPhase(&v);
    assert(v.phase==Lost&&v.life==0);

    int wins=0;
    for(unsigned seed=1;seed<=200;seed++){
        beginVoyage(&v,seed);
        while(v.phase!=Lost&&v.phase!=Won){
            assert(v.phase==Build&&v.tide<=Tides);
            for(int i=0;i<v.count;i++)for(int j=0;j<i;j++){
                Squall a=v.squall[i],b=v.squall[j];
                assert(a.cloud.x!=b.cloud.x||a.cloud.y!=b.cloud.y);
                assert(a.hit.x!=b.hit.x||a.hit.y!=b.hit.y);
            }
            for(int n=0;n<2;n++){
                int placed=0;
                for(int i=0;i<24&&!placed;i++){
                    ChartCell p=rim(i%2,i/2);
                    if(v.wall[indexAt(p.x,p.y)])continue;
                    for(int t=0;t<4&&!placed;t++){v.turn=t;placed=playAt(&v,p.x,p.y);}
                }
            }
            nextPhase(&v);
            while(v.shots&&v.cleared<v.count){
                int best=0,bx=0,by=0;
                for(int x=0;x<5;x++)for(int y=0;y<Rows;y++){
                    int n=burstSize(&v,x,y);
                    if(n>best){best=n;bx=x;by=y;}
                }
                assert(playAt(&v,bx,by));
            }
            nextPhase(&v);
            if(v.phase==Report)nextPhase(&v);
        }
        wins+=v.phase==Won;
    }
    printf("Greedy keeper survived %d of 200 voyages.\n",wins);
    assert(wins>0&&wins<200);
}
