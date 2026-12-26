#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../apps/HarborWatch/Watch.h"

/* Check the same paint calls that go to QuickDraw and the canvas. */
static unsigned surfaceColor(void){return 0xeeeeee;}
static unsigned textColor(void){return 0;}
static int hudIconFills;
static void fill(int x,int y,int w,int h,unsigned color){
    (void)color;
    assert(x>=0&&y>=0&&w>=0&&h>=0&&x+w<=Width&&y+h<=Height);
    if(y>=6&&y<28&&x>=11&&x<420&&w<=22&&h==1)hudIconFills++;
}
static void say(int x,int y,int size,int strong,unsigned color,const char *s){
    (void)size;(void)strong;(void)color;(void)s;
    assert(x>=0&&x<Width&&y>=0&&y<Height);
}
static void flushChart(void){}
#include "../apps/HarborWatch/Chart.h"
#include "../apps/HarborWatch/Panel.h"

static void paintThrough(int last){
    for(int tick=0;tick<=last;tick++){
        animateEffect(tick);
        paintGame();
    }
}

static void controls(void){
    makeSounds();
    for(int k=MasonryFX;k<=VolleyFX;k++){
        HarborClip clip=clips[k];
        int peak=0;
        for(int i=0;i<clip.frames;i++){
            int amp=magnitude(clip.pcm[2*i]);
            assert(clip.pcm[2*i]==clip.pcm[2*i+1]);
            if(amp>peak)peak=amp;
        }
        assert(peak>1000&&peak<32767&&clip.pcm[2*clip.frames-1]==0);
    }
    int boom=0,splash=0;
    for(int i=0;i<ShotFrames;i++){
        assert(shotPCM[2*i]==shotPCM[2*i+1]);
        if(i<ShotRate*FlightTicks/60)boom+=magnitude(shotPCM[2*i]);
        else splash+=magnitude(shotPCM[2*i]);
    }
    assert(boom>splash&&splash>0&&shotPCM[2*ShotFrames-1]==0);
    start(1);
    keyPress('m',1);
    assert(*soundText()&&soundMuted);
    act(ToggleSound,1);
    assert(!soundMuted);
    assert(*advanceText()&&!enabled(Undo));
    keyPress('?',1);
    assert(overlay==Instructions&&!enabled(Rotate));
    point(30,60);
    assert(overlay==Map);
    keyPress('r',1);
    assert(game.turn==1);
    for(int i=0;i<3;i++)keyPress('R',1);
    keyPress(' ',1);
    assert(game.lit[0]&&game.placed==1&&!launchReady());
    assert(effect==MasonryFX&&effectNumber==1&&flash);
    selectCell(8,3);
    assert(effectNumber==1);
    paintThrough(StoneTicks);
    assert(!flash);
    point(X0+11*Tile,Y0+9*Tile);
    assert(game.lit[1]&&!enabled(Rotate)&&launchReady());
    act(Guide,1);
    assert(!launchReady());
    keyPress(27,1);
    assert(launchReady());
    act(Undo,1);
    assert(!launchReady());
    point(X0+11*Tile,Y0+9*Tile);
    assert(launchReady());
    keyPress(13,1);
    keyPress(' ',1);
    assert(flash&&game.score>0&&game.shots==2);
    assert(effectNumber==4&&effect==CannonFX&&!launchReady());
    selectCell(10,3);
    assert(effectNumber==4&&effect==CannonFX&&!launchReady());
    paintThrough(FlightTicks);
    assert(flash==FlightTicks+1);
    paintThrough(ShotTicks);
    assert(!flash);
    keyPress('z',1);
    assert(!flash&&game.score==0&&game.shots==3);
    keyPress('z',1);
    assert(game.phase==Build&&game.placed==2&&launchReady());
    act(NewVoyage,2);
    assert(overlay==Confirm);
    keyPress(27,2);
    assert(overlay==Map&&game.placed==2);
    act(Advance,1);
    act(Advance,1);
    assert(!enabled(Undo)&&game.phase==Report);
    assert(effect==VolleyFX&&beforeVolley.phase==Signal&&flash);
    act(ToggleSound,1);
    paintThrough(VolleyTicks-1);
    assert(flash==VolleyTicks&&soundMuted);
    act(ToggleSound,1);
    act(Advance,1);
    assert(!enabled(Undo)&&game.roundNo==2&&!flash);
}

static void fleetCombat(void){
    start(7);
    game.roundNo=4;
    forecast(&game);
    selectCell(8,3);
    selectCell(11,9);
    act(Advance,1);
    Raider *heavy=&game.fleet[game.count-1];
    assert(game.shots==4&&heavy->hull==2);
    selectCell(heavy->pos.x,heavy->pos.y);
    assert(heavy->hull==1);
    paintThrough(ShotTicks);
    selectCell(heavy->pos.x,heavy->pos.y);
    assert(!heavy->hull);
    act(Undo,1);
    assert(heavy->hull==1&&game.shots==3);
    act(Advance,1);
    assert(incoming());
    for(int i=0;i<game.count;i++){
        Raider s=game.fleet[i];
        assert(game.wall[indexAt(s.hit.x,s.hit.y)]==!s.hull);
    }
    paintThrough(SalvoHit);
    assert(!incoming());
    paintThrough(VolleyTicks);
    start(1);
    selectCell(8,3);
    selectCell(11,9);
    act(Advance,1);
    for(int i=0;i<game.count;i++)if(game.fleet[i].hull)
        selectCell(game.fleet[i].pos.x,game.fleet[i].pos.y);
    assert(game.cleared==game.count);
    unsigned events=effectNumber;
    act(Advance,1);
    assert(!flash&&effectNumber==events&&game.damage==0);
}

static void checkSprites(void){
    initAtlas();
    unsigned total=0;
    for(int i=0;i<ATLAS_COUNT;i++){
        AtlasEntry e=atlasTable[i];
        assert(e.w>0&&e.h>0&&e.off==total);
        total+=(unsigned)e.w*e.h;
    }
    assert(total==ATLAS_TOTAL);
    /* First-frame HUD icons must decode the atlas before chart() runs. */
    atlasReady=0;
    memset(atlasData,0,sizeof atlasData);
    hudIconFills=0;
    start(7);
    paintGame();
    assert(atlasReady&&hudIconFills>100);
    /* 16-mask cardinal wall auto-tiling on open, sealed, and overlapped rings. */
    assert(wallTileId(10,1,&game)==ATLAS_WALL_0+10);
    assert(wallTileId(10,5,&game)==ATLAS_WALL_0+10);
    assert(wallTileId(12,3,&game)==ATLAS_WALL_0+5);
    assert(wallTileId(8,1,&game)==ATLAS_WALL_0+6);
    assert(wallTileId(12,1,&game)==ATLAS_WALL_0+12);
    assert(wallTileId(8,5,&game)==ATLAS_WALL_0+3);
    assert(wallTileId(12,5,&game)==ATLAS_WALL_0+9);
    assert(wallTileId(8,2,&game)==ATLAS_WALL_CRUMBLE_S);
    assert(wallTileId(8,4,&game)==ATLAS_WALL_CRUMBLE_N);
    Voyage sealed=game;
    sealed.wall[indexAt(8,3)]=1;
    checkRings(&sealed);
    assert(wallTileId(8,3,&sealed)==ATLAS_WALL_0+5);
    sealed.wall[indexAt(9,2)]=1;
    checkRings(&sealed);
    assert(wallTileId(9,1,&sealed)==ATLAS_WALL_0+14);
    assert(wallTileId(8,2,&sealed)==ATLAS_WALL_0+7);
    assert(wallTileId(9,2,&sealed)==ATLAS_WALL_0+9);
    /* Regression checks: incoming volley masking/skip, 1x1 rotate disable,
       context-accurate Undo notices, and full paint-bounds coverage. */
    start(7);
    game.plan[0]=3;
    assert(!enabled(Rotate));
    game.plan[0]=0;
    assert(enabled(Rotate));
    aim(8,3);paintGame();
    aim(10,3);paintGame();
    selectCell(8,3);
    assert(game.lit[0]&&!game.lit[1]);
    aim(11,9);paintGame();
    selectCell(11,9);paintGame();
    act(Advance,1);
    act(Undo,1);
    assert(game.phase==Build&&game.placed==2&&strstr(notice,"Returned to build"));
    game.roundNo=4;forecast(&game);
    selectCell(8,3);selectCell(11,9);act(Advance,1);
    Raider *heavy=&game.fleet[game.count-1];
    aim(0,0);paintGame(); /* zero-hit muted reticle */
    aim(heavy->pos.x,heavy->pos.y);paintGame();
    selectCell(heavy->pos.x,heavy->pos.y);
    paintThrough(ShotTicks);
    act(Undo,1);
    assert(game.phase==Signal&&strstr(notice,"Shot undone"));
    selectCell(heavy->pos.x,heavy->pos.y);
    paintThrough(ShotTicks);
    aim(heavy->pos.x,heavy->pos.y);paintGame();
    act(Advance,1);
    assert(incoming()&&strcmp(advanceText(),"Skip volley")==0);
    assert(strcmp(liveNotice(),"Enemy ships are firing at the numbered targets.")==0);
    act(Advance,1); /* Skip volley must reveal Report, not jump to next round. */
    assert(!flash&&!incoming()&&game.phase==Report);
    assert(strcmp(advanceText(),"Next round")==0);
    paintGame();
    act(Guide,1);paintGame();keyPress(27,1);
    act(NewVoyage,1);paintGame();keyPress(27,1);
    game.phase=Won;paintGame();
    game.phase=Lost;paintGame();
}

int main(void){
    controls();
    fleetCombat();
    checkSprites();
    Voyage v;
    beginVoyage(&v,1);
    assert(!v.lit[0]&&!v.lit[1]);
    assert(!playAt(&v,10,3)&&!playAt(&v,1,1)&&!playAt(&v,8,0));
    assert(playAt(&v,8,3)&&v.lit[0]&&!v.lit[1]);
    assert(playAt(&v,11,9)&&v.lit[1]&&!playAt(&v,15,2));
    nextPhase(&v);
    assert(v.shots==3&&!playAt(&v,10,3));
    for(int i=0;i<v.count;i++)if(v.fleet[i].hull)
        assert(playAt(&v,v.fleet[i].pos.x,v.fleet[i].pos.y));
    nextPhase(&v);
    assert(v.life==Lives&&v.phase==Report&&v.damage==0);
    beginVoyage(&v,5);
    while(v.phase!=Lost&&v.phase!=Won)nextPhase(&v);
    assert(v.phase==Lost&&v.life==0);

    int wins=0;
    for(unsigned seed=1;seed<=200;seed++){
        beginVoyage(&v,seed);
        while(v.phase!=Lost&&v.phase!=Won){
            assert(v.phase==Build&&v.roundNo<=Rounds);
            for(int i=0;i<v.count;i++)for(int j=0;j<i;j++){
                Raider a=v.fleet[i],b=v.fleet[j];
                assert(a.pos.x!=b.pos.x||a.pos.y!=b.pos.y);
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
