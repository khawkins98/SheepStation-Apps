#pragma once
/* Shared pixel-art sprites and theme-aware bevel helpers for Harbor Watch.
   All blitting goes through fill() and clips strictly to the target viewport
   so QuickDraw, Canvas, and bounds assertions share identical pixels. */

enum {
    Night=0x203042, Deep=0x183d54, Grid=0x374b5c,
    Foam=0xc9f2e7, Sun=0xffd675, Honey=0xf5c587,
    Snow=0xfff9df, SignalRed=0xc13e36, Mint=0xaddbc8,
    Pine=0x275947, Sage=0x457568, Sky=0x476988
};

static unsigned tintRGB(unsigned rgb,int delta){
    int r=(int)((rgb>>16)&255)+delta;
    int g=(int)((rgb>>8)&255)+delta;
    int b=(int)(rgb&255)+delta;
    if(r<0)r=0;else if(r>255)r=255;
    if(g<0)g=0;else if(g>255)g=255;
    if(b<0)b=0;else if(b>255)b=255;
    return ((unsigned)r<<16)|((unsigned)g<<8)|(unsigned)b;
}

static void bevelFrame(int x,int y,int w,int h,unsigned surface,int recessed){
    unsigned hi=tintRGB(surface,recessed?-56:44);
    unsigned lo=tintRGB(surface,recessed?44:-56);
    fill(x,y,w,1,hi);
    fill(x,y,1,h,hi);
    fill(x,y+h-1,w,1,lo);
    fill(x+w-1,y,1,h,lo);
}

static void bevelSwatch(int x,int y,int w,int h,unsigned body,unsigned surface){
    bevelFrame(x,y,w,h,surface,1);
    fill(x+1,y+1,w-2,h-2,body);
    fill(x+1,y+1,w-2,1,tintRGB(body,42));
    fill(x+1,y+1,1,h-2,tintRGB(body,42));
    fill(x+1,y+h-2,w-2,1,tintRGB(body,-42));
    fill(x+w-2,y+1,1,h-2,tintRGB(body,-42));
}

static unsigned palColor(char c){
    switch(c){
        case 'k': return 0x16222e;
        case 'w': return 0xfff9df;
        case 'W': return 0xdcd5c5;
        case 'l': return 0xe3dfd2;
        case 's': return 0xa7b0b8;
        case 'm': return 0x7b8693;
        case 'c': return 0x4b5866;
        case 'a': return 0x2c3743;
        case 'r': return 0xc13e36;
        case 'R': return 0xe35c47;
        case 'd': return 0x872924;
        case 'y': return 0xffec9e;
        case 'g': return 0xffd675;
        case 'h': return 0xd89f48;
        case 'H': return 0x8c5c22;
        case 'o': return 0xf27d3b;
        case 'O': return 0x3b2c25;
        case 'D': return 0x241d1c;
        case 't': return 0xa46635;
        case 'T': return 0x6b3e20;
        case 'p': return 0x5d9162;
        case 'P': return 0x376a48;
        case 'q': return 0x214a37;
        case 'Q': return 0x153226;
        case 'b': return 0x6b8aa0;
        case 'B': return 0x3a5268;
        case 'f': return 0xc9f2e7;
        case 'u': return 0x4f7f93;
        case 'U': return 0x31596c;
        case 'n': return 0x8e897d;
        case 'N': return 0x575b5f;
        case 'e': return 0x423c40;
        case 'E': return 0xb5b0a4;
        case 'z': return 0x2e4c3d;
        case 'v': return 0xf8e3a2;
        default:  return 0x000000;
    }
}

static void blitClipped(int x,int y,int w,int h,const char *const *rows,
                        int minX,int minY,int maxX,int maxY){
    for(int j=0;j<h;j++){
        int py=y+j;
        if(py<minY||py>=maxY)continue;
        const char *row=rows[j];
        int i=0;
        while(i<w){
            char ch=row[i];
            if(ch=='.'){i++;continue;}
            int start=i;
            while(i<w&&row[i]==ch)i++;
            int x1=x+start,x2=x+i;
            if(x1<minX)x1=minX;
            if(x2>maxX)x2=maxX;
            if(x2>x1)fill(x1,py,x2-x1,1,palColor(ch));
        }
    }
}

static void blitChart(int x,int y,int w,int h,const char *const *rows){
    blitClipped(x,y,w,h,rows,X0,Y0,X0+BW,Y0+BH);
}

static void blitUI(int x,int y,int w,int h,const char *const *rows){
    blitClipped(x,y,w,h,rows,0,0,Width,Height);
}

/* 28x30 heroic coastal lighthouses (drawn at x-2, y-6 inside the chart). */
static const char *const spriteLightLit[30]={
    ".............kk.............",
    "............kRrk............",
    "...........kRRrdk...........",
    "..........kRRrrddk..........",
    ".........kRRrrrrddk.........",
    "........kRRrrrrrrddk........",
    ".......khhhhhhhhhhhhk.......",
    "..ggg...kaaaaaaaaaak...ggg..",
    ".gyygg..kgyyywwyyggk..ggyyg.",
    "yyyyyyy.kgyyywyygggk.yyyyyyy",
    "vvvvyyy.kgyyywwyyggk.yyyvvvv",
    ".ggggg..kgyyywyygggk..ggggg.",
    ".......kacawacawacack.......",
    ".......klllllssssccck.......",
    "........kkRrrrrrrdkk........",
    "........kRRrrrrrrddk........",
    "........kRRrrrrrrddk........",
    "........kwwwwwWWWWWk........",
    "........kwwwwwWWWWWk........",
    ".......kRRrrrrrrrrddk.......",
    ".......kRRrrrrrrrrddk.......",
    ".......kwwwwwWWWWWWWk.......",
    ".......kwwwwkWWWWWWWk.......",
    "......kRRrrkaOWrrrdddk......",
    "......kRRrrkaOWrrrdddk......",
    "......kwwwwwWWWWWWWWWk......",
    ".....kkmmmmssmmssmmcckk.....",
    "....knnnsssmmsmmssmcNNok....",
    "...kNNNNnnnmmmmmmNNNNNNok...",
    "....kkkkkkkkkkkkkkkkkkkk...."
};

static const char *const spriteLightOpen[30]={
    ".............kk.............",
    "............kRrk............",
    "...........kRRrdk...........",
    "..........kRRrrddk..........",
    ".........kRRrrrrddk.........",
    "........kRRrrrrrrddk........",
    ".......kccaaaaaaaaack.......",
    "........kaaaaaaaaaak........",
    "........kbbbBBaBBBak........",
    "........kbbBBBaBBaak........",
    "........kbBBBBaBBaak........",
    "........kBBBBBaBBaak........",
    ".......kacawacawacack.......",
    ".......klllllssssccck.......",
    "........kkRrrrrrrdkk........",
    "........kRRrrrrrrddk........",
    "........kRRrrrrrrddk........",
    "........kwwwwwWWWWWk........",
    "........kwwwwwWWWWWk........",
    ".......kRRrrrrrrrrddk.......",
    ".......kRRrrrrrrrrddk.......",
    ".......kwwwwwWWWWWWWk.......",
    ".......kwwwwkWWWWWWWk.......",
    "......kRRrrkaOWrrrdddk......",
    "......kRRrrkaOWrrrdddk......",
    "......kwwwwwWWWWWWWWWk......",
    ".....kkmmmmssmmssmmcckk.....",
    "....knnnsssmmsmmssmcNNok....",
    "...kNNNNnnnmmmmmmNNNNNNok...",
    "....kkkkkkkkkkkkkkkkkkkk...."
};

/* 22x22 HUD crest echoing the HarborWatch Finder icon. */
static const char *const spriteCrest[22]={
    "..........kk..........",
    ".........kRrk.........",
    "........kRRrdk........",
    ".......khhhhhhk.......",
    "........kgywgk........",
    "........kgyygk........",
    ".......kacssack.......",
    "........kRrrdk........",
    "........kwwWWk........",
    ".......kRrrrddk.......",
    ".......kwwwWWWk.......",
    "..kk..kRrrrrrdkk..kk..",
    ".klk.kkwwwWWWWkk..kmk.",
    ".klskkRrrrrrrddk.ksmk.",
    ".klsmslsmssmmccmsmmck.",
    ".ksmmssssmmssmmmsssck.",
    "kksmssmmssmmmmssmmcckk",
    "knnosssmmssmmssmmcconk",
    "kftbbtfbbtfbbtfbbtfbtk",
    "kTbbttTTbbttTTbbttTTbk",
    ".kkkkkkkkkkkkkkkkkkkk.",
    "......................"
};

/* 16x18 mini lighthouses for the tactical sidebar North/South rows. */
static const char *const spriteMiniLightLit[18]={
    ".......kk.......",
    "......kRrk......",
    ".....kRRrdk.....",
    "....khhhhhhk....",
    ".gg..kgyygk..gg.",
    "yyyy.kgywgk.yyyy",
    ".gg..kgyygk..gg.",
    "....kacssack....",
    ".....kRrrdk.....",
    ".....kwwWWk.....",
    "....kRrrrddk....",
    "....kwwwWWWk....",
    "...kRrrrrrddk...",
    "...kwwwkWWWWk...",
    "...kRrrkrrddk...",
    "..knnnssmmccNk..",
    "..kNNnmmmmmmNk..",
    "...kkkkkkkkkk..."
};

static const char *const spriteMiniLightOpen[18]={
    ".......kk.......",
    "......kRrk......",
    ".....kRRrdk.....",
    "....kcaaaack....",
    ".....kbBBak.....",
    ".....kBBaak.....",
    ".....kBBaak.....",
    "....kacssack....",
    ".....kRrrdk.....",
    ".....kwwWWk.....",
    "....kRrrrddk....",
    "....kwwwWWWk....",
    "...kRrrrrrddk...",
    "...kwwwkWWWWk...",
    "...kRrrkrrddk...",
    "..knnnssmmccNk..",
    "..kNNnmmmmmmNk..",
    "...kkkkkkkkkk..."
};

/* 26x24 sailing warships (drawn at x-1, top). Clean main sail spans
   x=4..14, y=4..13 so the centered 9pt numeral never touches rigging. */
static const char *const spriteShipLight[24]={
    ".............kk...........",
    "........kkkkkkrk..........",
    "......kRRrrrkk............",
    "....kkkkkkkkkkk.kk........",
    "...kwwwwwwwwwwWkwwk.......",
    "...kwwwwwwwwwwWkwwwk......",
    "..kwwwwwwwwwwwWkwwwwk.....",
    "..kwwwwwwwwwwwWkwwwwwk....",
    "..kwwwwwwwwwwwWkwwwwwk....",
    "..kwwwwwwwwwwwWkwwwwWk....",
    "..kwwwwwwwwwwwWkwwwWWk....",
    "..kwwwwwwwwwwWWkWWWWWk....",
    "...kWWWWWWWWWWWkWWWWk.....",
    "...kWWWWWWWWWWWkWWWWk.....",
    "....kkkkkkkkkkk.kkkk..kk..",
    ".kkkkkkkkkkkkkkkkkkkkkkk..",
    ".kghhhhhhhhhhtttttttthhgk.",
    "..kttktTktTktTktTktTktTk..",
    "..kTTTTTTTTTTTTTTTTTTTTk..",
    "...kTTTTttttTTTTTTTTTTk...",
    "....kkkkkkkkkkkkkkkkkk....",
    "..ffff.fffffff.fffff......",
    "..........................",
    ".........................."
};

static const char *const spriteShipHeavy[24]={
    ".............kk...........",
    "........kkkkkkgk..........",
    "......kgggYYk.k...........",
    "....kkkkkkkkkkk.kk........",
    "...kRRRRRRRRRRrkRRk.......",
    "...kRRRRrrrrrrrkRRrk......",
    "..kRRRRrrrrrrrrkrRrrk.....",
    "..kRRRrrrrrrrrrkrrrrrk....",
    "..kRRRrrrrrrrrrkrrrrrk....",
    "..kRRRrrrrrrrrrkrrrrdk....",
    "..kRRRrrrrrrrrdkrrrddk....",
    "..kRRRrrrrrrrddkrrdddk....",
    "...krrrrrrrrrddkddddk.....",
    "...krrrrrrrrrddkddddk.....",
    "....kkkkkkkkkkk.kkkk..kk..",
    ".kkkkkkkkkkkkkkkkkkkkkkk..",
    ".kgggghhhhhhhTTTTTTThhggk.",
    "..kaHkTkaHkTkaHkTkaHkTak..",
    "..kTTTTTTTTTTTTTTTTTTTTk..",
    "...kHHHHHHHHHHHHHHHHHHk...",
    "....kkkkkkkkkkkkkkkkkk....",
    "..ffff.fffffff.fffff......",
    "..........................",
    ".........................."
};

/* 26x22 wheeled iron coastal cannon facing seaward (left). */
static const char *const spriteCannon[22]={
    "..........................",
    "..........................",
    "..........................",
    "..........................",
    "..kkk.....................",
    ".kggskkkkkkkkkkk..........",
    ".kskkssssssssssskkk.......",
    ".kskkmmmmmmmmmmmccck......",
    ".kskkccccccccccccccakk....",
    ".kggkcaaaaaaaaaaaaaak.....",
    "..kkk..ktttttttttttk......",
    ".......ktTTHHHHHHtttk.....",
    "......kkTTTTTTTTTTTTkk....",
    ".....ktkkTTHkTTtkktttkk...",
    "....ktkssktkkkkttksksttk..",
    "....ktkskkthgghtkskskstk..",
    "....ktkskkthHHhtkskskstk..",
    ".....ktkkTTTTTTTTkttktk...",
    "......kTTTTTTTTTTTTTTk....",
    ".....zzkkkkkkkkkkkkkkzz...",
    "......zzzzzzzzzzzzzzzz....",
    ".........................."
};

/* Three distinct coastal pine/cypress variants with SE ground shadows. */
static const char *const spritePineTall[22]={
    "........kk........",
    ".......kppk.......",
    "......kpPPqk......",
    ".....kppPPqqk.....",
    "......kpPPqk......",
    ".....kppPPPqqk....",
    "....kppPPPPPqqk...",
    "...kppPPPPPPPqqk..",
    "....kpPPPPPPqqk...",
    "...kppPPPPPPPqqk..",
    "..kppPPPPPPPPqqqk.",
    ".kppPPPPPPPPPPqqqk",
    "..kppPPPPPPPPqqqk.",
    "..kppPPPPPPPPPqqk.",
    "...kkqqqqqqqqqkk..",
    "......kttTTkz.....",
    "......kttTTkzzz...",
    "......kttTTkzzzz..",
    ".....zzkkkkzzzzz..",
    "......zzzzzzzzz...",
    "..................",
    ".................."
};

static const char *const spritePineBroad[20]={
    ".........kk.........",
    ".......kkppkk.......",
    ".....kkppPPqqkk.....",
    "....kpppPPPPqqqk....",
    "...kppPPPPPPPPqqk...",
    "....kppPPPPPPqqk....",
    "...kppPPPPPPPPqqk...",
    "..kppPPPPPPPPPPqqk..",
    ".kppPPPPPPPPPPPPqqk.",
    "..kppPPPPPPPPPPqqk..",
    ".kppPPPPPPPPPPPPqqqk",
    "kppPPPPPPPPPPPPPPqqk",
    ".kppPPPPPPPPPPPPqqk.",
    "..kkqqqqqqqqqqqqkk..",
    ".......ktTTkz.......",
    ".......ktTTkzzzz....",
    ".......ktTTkzzzzz...",
    "......zzkkkkzzzzz...",
    ".......zzzzzzzzz....",
    "...................."
};

static const char *const spritePineTwin[20]={
    ".....kk........kk.....",
    "....kppk......kpqk....",
    "...kpPPqk....kppPqk...",
    "..kppPPqqk..kppPPqqk..",
    "...kpPPqk..kppPPPPqqk.",
    "..kppPPPqqk..kpPPPPqk.",
    ".kppPPPPqqk.kppPPPPqqk",
    "..kppPPPPqqkppPPPPPPqk",
    ".kppPPPPPPqqPPPPPPPqqk",
    "..kppPPPPqqPPPPPqqqqk.",
    "...kkqqqqqkkqqqqqqkk..",
    ".....ktTTk...ktTTkz...",
    ".....ktTTk...ktTTkzzz.",
    ".....ktTTk...ktTTkzzzz",
    "....zzkkkkz.zzkkkkzzzz",
    ".....zzzzz...zzzzzzzz.",
    "......................",
    "......................",
    "......................",
    "......................"
};

/* 24x24 charred impact crater with fractured stone chips and hot embers. */
static const char *const spriteCrater[24]={
    "........................",
    "........................",
    ".......nn......mm.......",
    ".....nNOOkk..kkOOm......",
    "....mOODDDDDDDDOOOm.....",
    "...nODDDDDDDDDDDDDOm....",
    "...kODDDDOOOOOODDDDk....",
    "..mODDDDOoeeeeoODDDOn...",
    "..kODDDDoegggoODDDDDOk..",
    "..kODDDDoegyoOODDDDDOk..",
    ".mODDDDDOoeeooDDDDDDDk..",
    ".kODDDDDDOOOODDDDDDDDOm.",
    ".kODDDDDDDDDDDDDDDDDDOk.",
    "..kODDDDDDOooODDDDDDOk..",
    "..nODDDDDDogeoDDDDDDOn..",
    "...kODDDDDOooODDDDDDk...",
    "...mOODDDDDDDDDDDDOOm...",
    "....nOOODDDDDDDDOOOn....",
    ".....smNOOOOOOOONms.....",
    "......m..mNkkNm..m......",
    ".....s....s..n....m.....",
    "........................",
    "........................",
    "........................"
};

/* 18x16 coastal basalt sea stack with double white surf collar. */
static const char *const spriteRock[16]={
    "..................",
    ".......kkkk.......",
    ".....kknnnnok.....",
    "....knnnnnnnok....",
    "...knnnslnnnoak...",
    "..knnnssmnnnNaak..",
    "..knnnsmmnnNNNak..",
    ".knnnmmmoNNNaaak..",
    ".koonmmoooNaaaak..",
    ".kfNNNNNooNaaaf...",
    "fffkNNNNNNNaakffff",
    ".ffffffffffffffff.",
    "..fff.ffffff.fff..",
    "....ff......ff....",
    "..................",
    ".................."
};

/* 14x20 glowing glass oil-lantern icons for the HUD FUEL meter. */
static const char *const spriteLanternLit[20]={
    ".....kkkk.....",
    "....khhhhk....",
    ".....kkkk.....",
    "...kkhhhhkk...",
    "..khhhhhhhhk..",
    "..kHggggggHk..",
    ".g.kgywwygk.g.",
    ".g.kgywwygk.g.",
    ".g.kgywyygk.g.",
    ".g.kgyyyggk.g.",
    ".g.kgggyggk.g.",
    "...kgggghgk...",
    "..kHghhhhgHk..",
    "..khhhhhhhhk..",
    "...kHHHHHHk...",
    "..khhhhhhhhk..",
    "..kHHHHHHHHk..",
    "...kkkkkkkk...",
    "..............",
    ".............."
};

static const char *const spriteLanternOut[20]={
    ".....kkkk.....",
    "....kcccck....",
    ".....kkkk.....",
    "...kkcccckk...",
    "..kcccccccck..",
    "..kaBBBBBBak..",
    "...kBBaaBBk...",
    "...kBBaaBBk...",
    "...kBaaaaBk...",
    "...kBaaaaBk...",
    "...kaaaaaak...",
    "...kaaaaaak...",
    "..kaaaaaaaak..",
    "..kcccccccck..",
    "...kaaaaaak...",
    "..kcccccccck..",
    "..kaaaaaaaak..",
    "...kkkkkkkk...",
    "..............",
    ".............."
};

/* 13x13 shaded brass cannonball / recessed socket icons for Cannons SHOTS. */
static const char *const spriteBallOn[13]={
    "....kkkkk....",
    "..kkhhggghk..",
    ".khggyyyyghk.",
    ".kggyywwygHk.",
    "khggywyyggHHk",
    "khggggggghHHk",
    "khggggghhHHHk",
    "kHggghhhHHHHk",
    "kHHhhhhHHHHHk",
    ".kHHHHHHHHak.",
    ".kaHHHHHHaak.",
    "..kkaaaaaak..",
    "....kkkkk...."
};

static const char *const spriteBallOff[13]={
    "....kkkkk....",
    "..kkaaBBaak..",
    ".kaBBBBBBBBk.",
    ".kaBaaaaaaBk.",
    "kaBaaBBaaaaBk",
    "kaBaaaaaaaaBk",
    "kaBaaaaaaaaBk",
    "kaBaaaaaaaaBk",
    "kaBaaaaaaaaBk",
    ".kBaaaaaaaak.",
    ".kccaaaaacck.",
    "..kkccccckk..",
    "....kkkkk...."
};

/* 30x30 refined nautical compass rose watermark for deep NW ocean. */
static const char *const spriteCompass[30]={
    "..............uu..............",
    "..............uu..............",
    ".............uUUu.............",
    ".............uUUu.............",
    "............uU..Uu............",
    "............uU..Uu............",
    "...........uUu..uUu...........",
    "......u....uUu..uUu....u......",
    ".......u...uUu..uUu...u.......",
    "........u.uU..uu..Uu.u........",
    ".........uuU..uu..Uuu.........",
    "..........uU.uuuu.Uu..........",
    ".....uu...u.uUUUUu.u...uu.....",
    "...uUUUUuuu.uU..Uu.uuuUUUUu...",
    "uuU.....uuuuU.uu.Uuuuu.....Uuu",
    "uuU.....uuuuU.uu.Uuuuu.....Uuu",
    "...uUUUUuuu.uU..Uu.uuuUUUUu...",
    ".....uu...u.uUUUUu.u...uu.....",
    "..........uU.uuuu.Uu..........",
    ".........uuU..uu..Uuu.........",
    "........u.uU..uu..Uu.u........",
    ".......u...uUu..uUu...u.......",
    "......u....uUu..uUu....u......",
    "...........uUu..uUu...........",
    "............uU..Uu............",
    "............uU..Uu............",
    ".............uUUu.............",
    ".............uUUu.............",
    "..............uu..............",
    "..............uu.............."
};
