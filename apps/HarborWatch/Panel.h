#pragma once
static void panel(void){
    const Voyage *display=incoming()?&beforeVolley:&game;
    fill(456,46,152,174,Night);
    fill(458,48,148,34,Deep);
    say(469,70,16,1,Snow,incoming()?"Incoming!":phases[game.phase]);
    for(int i=0;i<2;i++){
        int y=88+28*i;
        lighthouse(466,y,display->lit[i]);
        say(496,y+16,11,1,Snow,i?"South":"North");
        say(554,y+16,10,1,display->lit[i]?Mint:Sun,display->lit[i]?"LIT":"OPEN");
    }
    fill(466,146,132,1,0x53717d);
    if(game.phase==Build){
        say(468,165,10,1,Sun,"STONE");
        integer(516,165,10,Snow,2-game.placed);
        if(game.placed<2){
            for(int i=0;i<3;i++){
                ChartCell p=block(&game,i);
                int x=488+p.x*12,y=182+p.y*12;
                fill(x,y,11,11,p.x||p.y?0xb5c6cf:Mint);chartFrame(x,y,11,11,Snow);
            }
            say(526,185,10,0,Snow,"R rotates");
            say(526,200,10,0,Snow,"Z undoes");
        }else say(468,192,12,1,Mint,"Ready to fire");
    }else if(game.phase==Signal){
        say(468,166,10,1,Sun,"FLARES");
        for(int i=0;i<3+(game.roundNo>=4);i++){
            int x=527+i*19;
            fill(x,154,14,15,i<game.shots?Sun:0x496074);
            fill(x+5,156,4,11,Night);fill(x+2,160,10,3,Night);
        }
        say(468,189,12,1,Snow,"Ships left");
        integer(580,189,12,Mint,game.count-game.cleared);
        say(468,207,10,0,Snow,"Click the sea to fire");
    }else if(incoming()){
        say(468,169,12,1,Sun,"Ships firing");
        integer(580,169,12,Snow,game.count-game.cleared);
        say(468,193,11,0,Snow,"Watch the walls!");
    }else{
        say(468,167,11,1,Sun,"Ships sunk");
        integer(584,167,11,Snow,game.cleared);
        say(468,189,11,1,Sun,"Fuel lost");
        integer(584,189,11,Snow,game.damage);
        say(468,207,10,0,Snow,game.damage?"Patch the gaps":"Both lights safe");
    }
    fill(459,341,10,10,SignalRed);say(476,351,10,0,textColor(),"Strike");
    fill(531,341,10,10,0xe9ce87);say(548,351,10,0,textColor(),"Safe");
}
static void overlayCard(void){
    int guide=overlay==Instructions;
    int y=guide?70:141,h=guide?262:120;
    fill(39,y+5,387,h,0x172b38);fill(34,y,387,h,Snow);
    chartFrame(34,y,387,h,Night);chartFrame(37,y+3,381,h-6,Deep);
    fill(39,y+5,377,33,Night);
    say(53,y+28,16,1,Sun,guide?"Keeper's log":overlay==Confirm?"Leave this voyage?":
        game.phase==Won?"Dawn over the headlands":"The harbor went dark");
    if(guide){
        const char *lines[]={
            "Keep fuel through seven rounds. No clock is running.",
            "1   Build on grass. Cover the + gaps in both rings.",
            "Overlap stones. Seal the ring to protect a light.",
            "Diagonal joints hold. Gold land is safe.",
            "2   Launch flares. Each lit tower adds one shot.",
            "Hit ships in a 3 by 3 square. Red sails need two hits.",
            "Ship numbers match their targets on the walls.",
            "3   End turn. Survivors fire at your walls.",
            "Lose one fuel per open tower. Repair next round.",
            "Arrows aim. Space plays. R rotates. Z undoes.",
            "Return advances. Escape closes this guide."
        };
        for(int i=0;i<11;i++)say(52,y+58+18*i,12,i==1||i==4||i==7,Night,lines[i]);
    }else if(overlay==Confirm){
        say(53,y+65,12,1,Night,"Start over and reset your score?");
        say(53,y+91,12,0,Night,"Click the map or press Escape to keep playing.");
    }else{
        say(53,y+65,12,1,Night,game.phase==Won?"Seven attacks repelled. The shipping lane is safe.":"No fuel left. Try catching two ships with one flare.");
        say(53,y+93,12,1,Deep,"Score");integer(108,y+93,12,Night,game.score);
        say(212,y+93,12,1,Deep,"Best this session");integer(350,y+93,12,Night,best);
    }
}
static void paintGame(void){
    /* Each terrain cell repaints itself. Clearing the whole chart first
       exposes a blank band during QuickDraw animation on slower Macs. */
    unsigned surface=surfaceColor();
    fill(0,36,Width,Y0-36,surface);
    fill(0,Y0,X0,BH,surface);
    fill(X0+BW,Y0,Width-X0-BW,BH,surface);
    fill(0,Y0+BH,Width,Height-Y0-BH,surface);
    fill(0,0,Width,35,Night);fill(0,34,Width,2,0x4ea899);
    lighthouse(13,5,1);
    say(45,23,16,1,Snow,"Harbor Watch");
    say(190,22,10,1,Mint,"ROUND");
    integer(242,23,14,Snow,game.roundNo);say(256,22,11,0,Snow,"/ 7");
    say(307,22,10,1,Mint,"FUEL");
    for(int i=0;i<Lives;i++){
        int x=346+17*i;
        fill(x+3,9,6,3,0xab9d7f);fill(x,12,12,14,i<(incoming()?beforeVolley.life:game.life)?Sun:0x486074);
        if(i<(incoming()?beforeVolley.life:game.life))fill(x+2,13,2,10,Snow);
    }
    say(467,22,10,1,Mint,"SCORE");integer(529,24,16,Snow,incoming()?beforeVolley.score:game.score);
    chartFrame(10,44,BW+4,BH+4,0x636977);chartFrame(11,45,BW+2,BH+2,Night);
    chart();panel();
    if(overlay||(game.phase>=Won&&!flash))overlayCard();
    fill(11,367,598,1,0x7d838a);
    say(13,384,11,1,textColor(),overlay==Instructions?"Click the chart to return.":overlay==Confirm?
        "Press Escape to cancel.":incoming()?"Enemy ships are firing at the numbered targets.":notice);
}
