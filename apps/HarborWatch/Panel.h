#pragma once
static unsigned footerSignal(void){
    if(overlay==Instructions)return Sky;
    if(overlay==Confirm)return Honey;
    if(incoming()||game.phase==Lost||(game.phase==Report&&game.damage))return SignalRed;
    if(game.phase==Won||launchReady()||(game.phase==Report&&!game.damage)||
       (game.phase==Signal&&game.cleared==game.count))return Sage;
    return Honey;
}
static int pieceHas(int gx,int gy){
    for(int i=0;i<3;i++){
        ChartCell p=block(&game,i);
        if(p.x==gx&&p.y==gy)return 1;
    }
    return 0;
}
static void pieceBlueprint(void){
    /* Recessed blueprint well drawing connected miniature battlement tiles. */
    bevelFrame(467,171,52,41,Night,1);
    fill(468,172,50,39,0x14212e);
    for(int i=0;i<3;i++){
        ChartCell p=block(&game,i);
        int x=487+p.x*12,y=185+p.y*12;
        int anchor=(p.x==0&&p.y==0);
        unsigned body=anchor?Mint:0x95a4b0;
        fill(x,y,12,12,body);
        if(!pieceHas(p.x,p.y-1)){fill(x,y,12,1,0x192430);fill(x,y+1,12,2,tintRGB(body,38));}
        if(!pieceHas(p.x,p.y+1)){fill(x,y+11,12,1,0x192430);fill(x,y+9,12,2,tintRGB(body,-40));}
        if(!pieceHas(p.x-1,p.y)){fill(x,y,1,12,0x192430);fill(x+1,y,2,12,tintRGB(body,24));}
        if(!pieceHas(p.x+1,p.y)){fill(x+11,y,1,12,0x192430);fill(x+9,y,2,12,tintRGB(body,-28));}
        if(anchor)fill(x+5,y+5,2,2,0x275947);
    }
}
static void panel(unsigned surface){
    const Voyage *display=incoming()?&beforeVolley:&game;
    bevelFrame(455,45,154,176,surface,1);
    fill(456,46,152,174,Night);
    fill(458,48,148,32,Deep);
    fill(458,80,148,1,Grid);
    say(469,70,16,1,Snow,incoming()?"Incoming!":phases[game.phase]);
    for(int i=0;i<2;i++){
        int y=87+29*i;
        blitUI(466,y,16,18,display->lit[i]?spriteMiniLightLit:spriteMiniLightOpen);
        say(492,y+13,11,1,Snow,i?"South":"North");
        say(552,y+13,10,1,display->lit[i]?Mint:Honey,display->lit[i]?"LIT":"OPEN");
    }
    fill(466,146,132,1,Grid);
    if(game.phase==Build){
        say(468,164,10,1,Honey,"STONE");
        integer(516,164,10,Snow,2-game.placed);
        if(game.placed<2){
            pieceBlueprint();
            say(528,187,10,0,Snow,"R rotates");
            say(528,203,10,0,Snow,"Z undoes");
        }else say(468,192,12,1,Mint,"Ready to fire");
    }else if(game.phase==Signal){
        say(468,165,10,1,Honey,"SHOTS");
        bevelFrame(523,151,76,19,Night,1);
        fill(524,152,74,17,0x14212e);
        for(int i=0;i<3+(game.roundNo>=4);i++){
            blitUI(526+i*18,154,13,13,i<game.shots?spriteBallOn:spriteBallOff);
        }
        say(468,189,12,1,Snow,"Ships left");
        integer(580,189,12,Mint,game.count-game.cleared);
        say(468,207,10,0,Snow,"Click the sea to fire");
    }else if(incoming()){
        say(468,169,12,1,Honey,"Ships firing");
        integer(580,169,12,Snow,game.count-game.cleared);
        say(468,193,11,0,Snow,"Watch the walls!");
    }else{
        say(468,167,11,1,Honey,"Ships sunk");
        integer(584,167,11,Snow,game.cleared);
        say(468,189,11,1,Honey,"Fuel lost");
        integer(584,189,11,Snow,game.damage);
        say(468,207,10,0,Snow,game.damage?"Patch the gaps":"Both lights safe");
    }
    bevelSwatch(459,342,11,11,SignalRed,surface);
    say(475,352,10,0,textColor(),"Strike");
    bevelSwatch(531,342,11,11,0xe8c67f,surface);
    say(547,352,10,0,textColor(),"Safe");
}
static void overlayCard(void){
    int guide=overlay==Instructions;
    int y=guide?70:141,h=guide?262:120;
    fill(39,y+5,387,h,0x142230);fill(34,y,387,h,Snow);
    chartFrame(34,y,387,h,Night);chartFrame(37,y+3,381,h-6,Deep);
    fill(39,y+5,377,33,Night);
    fill(39,y+37,377,2,0x4ea899);
    blitUI(46,y+10,22,22,spriteCrest);
    say(74,y+28,16,1,Sun,guide?"Keeper's log":overlay==Confirm?"Leave this voyage?":
        game.phase==Won?"Dawn over the headlands":"The harbor went dark");
    if(guide){
        const char *lines[]={
            "Keep fuel through seven rounds. No clock is running.",
            "1   Build on grass. Cover the + gaps in both rings.",
            "Overlap stones. Seal the ring to protect a light.",
            "Diagonal joints hold. Gold land is safe.",
            "2   Fire cannons. Each lit tower adds one shot.",
            "Hit ships in a 3 by 3 square. Red sails need two hits.",
            "Ship numbers match their targets on the walls.",
            "3   End turn. Survivors fire at your walls.",
            "Lose one fuel per open tower. Repair next round.",
            "Arrows aim. Space plays. R rotates. Z undoes.",
            "Return advances. Escape closes this guide."
        };
        for(int i=0;i<11;i++)say(52,y+58+18*i,12,i==1||i==4||i==7,Night,lines[i]);
    }else if(overlay==Confirm){
        say(53,y+66,12,1,Night,"Start over and reset your score?");
        say(53,y+92,12,0,Night,"Click the map or press Escape to keep playing.");
    }else{
        say(53,y+66,12,1,Night,game.phase==Won?"Seven attacks repelled. The shipping lane is safe.":"No fuel left. Try catching two ships with one shot.");
        say(53,y+94,12,1,Deep,"Score");integer(108,y+94,12,Night,game.score);
        say(212,y+94,12,1,Deep,"Best this session");integer(350,y+94,12,Night,best);
    }
}
static void paintGame(void){
    /* Each terrain cell repaints itself. Clearing the whole chart first
       exposes a blank band during QuickDraw animation on slower Macs. */
    unsigned surface=surfaceColor();
    int life=incoming()?beforeVolley.life:game.life;
    fill(0,36,Width,Y0-36,surface);
    fill(0,Y0,X0,BH,surface);
    fill(X0+BW,Y0,Width-X0-BW,BH,surface);
    fill(0,Y0+BH,Width,Height-Y0-BH,surface);
    fill(0,0,Width,34,Night);
    fill(0,33,Width,1,Grid);
    fill(0,34,Width,2,0x4ea899);
    blitUI(11,6,22,22,spriteCrest);
    say(39,23,16,1,Snow,"Harbor Watch");
    say(186,22,10,1,Mint,"ROUND");
    integer(238,23,14,Snow,game.roundNo);say(252,22,11,0,Snow,"/ 7");
    say(294,22,10,1,Mint,"FUEL");
    for(int i=0;i<Lives;i++){
        blitUI(330+18*i,7,14,20,i<life?spriteLanternLit:spriteLanternOut);
    }
    say(464,22,10,1,Mint,"SCORE");integer(526,24,16,Snow,incoming()?beforeVolley.score:game.score);
    bevelFrame(10,44,BW+4,BH+4,surface,1);
    chartFrame(11,45,BW+2,BH+2,Night);
    chart();panel(surface);
    if(overlay||(game.phase>=Won&&!flash))overlayCard();
    /* Family-style embossed rule and status indicator pip. */
    fill(0,365,Width,1,tintRGB(surface,-52));
    fill(0,366,Width,1,tintRGB(surface,44));
    bevelSwatch(13,374,11,11,footerSignal(),surface);
    say(30,384,11,1,textColor(),liveNotice());
}
