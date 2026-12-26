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
        case 'W': return 0xe0dace;
        case 'l': return 0xdcd7c8;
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
        case 'n': return 0x8e897d;
        case 'o': return 0x575b5f;
        case 'e': return 0x423c40;
        case 'E': return 0xb5b0a4;
        case 'z': return 0x2e4c3d;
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

/* 24x24 tapered lighthouse with red/white bands, brass gallery, and rock footing. */
static const char *const spriteLightLit[24]={
    "...........kk...........",
    "..........kRrk..........",
    ".........kRRrdk.........",
    "........kRRrrddk........",
    ".......khhhhhhhhk.......",
    "..gggg..kgywwygk..gggg..",
    "yyyyyyy.kgywyggk.yyyyyyy",
    ".gggggg.kgywwygk.gggggg.",
    ".......kacawacack.......",
    ".......kllllsscck.......",
    "........kRrrrrdk........",
    "........kRrrrrdk........",
    "........kwwwwWWk........",
    "........kwwwwWWk........",
    ".......kRrrrrrddk.......",
    ".......kRrrrrrddk.......",
    ".......kwwkWWWWWk.......",
    ".......kwwkaWWWWk.......",
    "......kRrrkarrdddk......",
    "......kRrrkarrrddk......",
    ".....kkmmmmssmmcckk.....",
    "....knnnssmmsmmccook....",
    "....kooonnmmmmmmoook....",
    ".....kkkkkkkkkkkkkk....."
};

static const char *const spriteLightOpen[24]={
    "...........kk...........",
    "..........kRrk..........",
    ".........kRRrdk.........",
    "........kRRrrddk........",
    ".......kccaaaaack.......",
    "........kbbBBaBk........",
    "........kbBBBaBk........",
    "........kBBaBaBk........",
    ".......kacawacack.......",
    ".......kllllsscck.......",
    "........kRrrrrdk........",
    "........kRrrrrdk........",
    "........kwwwwWWk........",
    "........kwwwwWWk........",
    ".......kRrrrrrddk.......",
    ".......kRrrrrrddk.......",
    ".......kwwkWWWWWk.......",
    ".......kwwkaWWWWk.......",
    "......kRrrkarrdddk......",
    "......kRrrkarrrddk......",
    ".....kkmmmmssmmcckk.....",
    "....knnnssmmsmmccook....",
    "....kooonnmmmmmmoook....",
    ".....kkkkkkkkkkkkkk....."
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
    "..knnnssmmccok..",
    "..koonmmmmmook..",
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
    "..knnnssmmccok..",
    "..koonmmmmmook..",
    "...kkkkkkkkkk..."
};

/* 24x24 sailing warships. Center main sail spans x=3..13, y=4..13 cleanly
   so the 9pt bold numeral sits centered without touching the yardarm. */
static const char *const spriteShipLight[24]={
    "............kk..........",
    ".......kkkkkkrk.........",
    ".....kRRrrrkk...........",
    "....kkkkkkkkkk.kk.......",
    "...kwwwwwwwwwWkwwk......",
    "...kwwwwwwwwwWkwwwk.....",
    "..kwwwwwwwwwwWkwwwwk....",
    "..kwwwwwwwwwwWkwwwwwk...",
    "..kwwwwwwwwwwWkwwwwwk...",
    "..kwwwwwwwwwwWkwwwwWk...",
    "..kwwwwwwwwwwWkwwwWWk...",
    "..kwwwwwwwwwWWkWWWWWk...",
    "...kWWWWWWWWWWkWWWWk....",
    "...kWWWWWWWWWWkWWWWk....",
    "....kkkkkkkkkk.kkkk..kk.",
    ".kkkkkkkkkkkkkkkkkkkkkk.",
    ".kghhhhhhhhhttttttthhg..",
    "..kttktTktTktTktTktTk...",
    "..kTTTTTTTTTTTTTTTTTk...",
    "...kTTttttTTTTTTTTTk....",
    "....kkkkkkkkkkkkkkk.....",
    "..ffff.ffffff.ffff......",
    "........................",
    "........................"
};

static const char *const spriteShipHeavy[24]={
    "............kk..........",
    ".......kkkkkkgk.........",
    ".....kgggYYk.k..........",
    "....kkkkkkkkkk.kk.......",
    "...kRRRRRRRRRrkRRk......",
    "...kRRRRrrrrrrkRRrk.....",
    "..kRRRRrrrrrrrkrRrrk....",
    "..kRRRrrrrrrrrkrrrrrk...",
    "..kRRRrrrrrrrrkrrrrrk...",
    "..kRRRrrrrrrrrkrrrrdk...",
    "..kRRRrrrrrrrdkrrrddk...",
    "..kRRRrrrrrrddkrrdddk...",
    "...krrrrrrrrddkddddk....",
    "...krrrrrrrrddkddddk....",
    "....kkkkkkkkkk.kkkk..kk.",
    ".kkkkkkkkkkkkkkkkkkkkkk.",
    ".kggghhhhhhhTTTTTThhgg..",
    "..kaHkTkaHkTkaHkTkaHk...",
    "..kTTTTTTTTTTTTTTTTTk...",
    "...kHHHHHHHHHHHHHHHk....",
    "....kkkkkkkkkkkkkkk.....",
    "..ffff.ffffff.ffff......",
    "........................",
    "........................"
};

/* 24x24 wheeled iron coastal cannon facing seaward (left). */
static const char *const spriteCannon[24]={
    "........................",
    "........................",
    "........................",
    "........................",
    "........................",
    "........................",
    "..kkk...................",
    ".kggskkkkkkkkkk.........",
    ".kskksssssssssskkk......",
    ".kskkmmmmmmmmmmccck.....",
    ".kskkccccccccccccack....",
    ".kggkcaaaaaaaaaaaak.....",
    "..kkk..ktttttttttk......",
    ".......ktTTHHHHHttk.....",
    "......kkTTTTTTTTTTkk....",
    ".....ktkkTTHkTTtkkttk...",
    "....ktkssktkkkkttksktk..",
    "....ktkskkthgghtkskstk..",
    "....ktkskkthHHhtkskstk..",
    ".....ktkkTTTTTTTTkttk...",
    "......kTTTTTTTTTTTTk....",
    ".......kkkkkkkkkkkk.....",
    "........................",
    "........................"
};

/* 18x20 layered evergreen coastal pines with SE shadows. */
static const char *const spritePineA[20]={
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
    "...kqqqqqqqqqqqk..",
    "......kttTTkz.....",
    "......kttTTkzzz...",
    "......kttTTkzzzz..",
    ".....zzkkkkzzzzz..",
    "......zzzzzzzzz...",
    ".................."
};

static const char *const spritePineB[20]={
    "........kk........",
    ".......kpqk.......",
    "......kppPqk......",
    ".....kppPPqqk.....",
    "....kppPPPPqqk....",
    ".....kpPPPPqk.....",
    "....kppPPPPqqk....",
    "...kppPPPPPPqqk...",
    "..kppPPPPPPPPqqk..",
    "...kppPPPPPPqqqk..",
    "..kppPPPPPPPPqqqk.",
    ".kpppPPPPPPPPqqqqk",
    "..kppPPPPPPPPqqqk.",
    "...kkqqqqqqqqqkk..",
    ".......ktTTkz.....",
    ".......ktTTkzzz...",
    ".......ktTTkzzzz..",
    "......zzkkkkzzzz..",
    ".......zzzzzzzz...",
    ".................."
};

/* 16x14 coastal basalt sea rock with white surf collar. */
static const char *const spriteRock[14]={
    "................",
    "......kkkk......",
    "....kknnnnok....",
    "...knnnnnnnok...",
    "..knnnssnnnoak..",
    "..knnnsmnnooak..",
    ".knnnmmmooooaak.",
    ".koonmmoooaaaak.",
    ".kfoooooooaaaf..",
    "fffkoooooooakfff",
    ".ffffffffffffff.",
    "...fff....ffff..",
    "................",
    "................"
};

/* 12x18 brass glass oil-lantern icons for the HUD FUEL meter. */
static const char *const spriteLanternLit[18]={
    "....kkkk....",
    "...khhhhk...",
    "....kkkk....",
    "..kkhhhhkk..",
    ".khhhhhhhhk.",
    ".kHggggggHk.",
    "..kgywwygk..",
    "..kgywwygk..",
    "..kgywyygk..",
    "..kgyyyggk..",
    "..kgggghgk..",
    ".kHghhhhgHk.",
    ".khhhhhhhhk.",
    "..kHHHHHHk..",
    ".khhhhhhhhk.",
    ".kHHHHHHHHk.",
    "..kkkkkkkk..",
    "............"
};

static const char *const spriteLanternOut[18]={
    "....kkkk....",
    "...kcccck...",
    "....kkkk....",
    "..kkcccckk..",
    ".kcccccccck.",
    ".kaBBBBBBak.",
    "..kBBaaBBk..",
    "..kBBaaBBk..",
    "..kBaaaaBk..",
    "..kBaaaaBk..",
    "..kaaaaaak..",
    ".kaaaaaaaak.",
    ".kcccccccck.",
    "..kaaaaaak..",
    ".kcccccccck.",
    ".kaaaaaaaak.",
    "..kkkkkkkk..",
    "............"
};

/* 13x13 shaded brass cannonball / empty socket icons for Cannons SHOTS. */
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

/* 28x28 subtle nautical compass rose watermark for deep NW ocean. */
static const char *const spriteCompass[28]={
    ".............uu.............",
    ".............uu.............",
    "............uBBu............",
    "............uBBu............",
    "...........uB..Bu...........",
    "...........uB..Bu...........",
    "..........uBu..uBu..........",
    "......u...uBu..uBu...u......",
    ".......u..uBu..uBu..u.......",
    "........u.uB.uu.Bu.u........",
    ".........uuB.uu.Buu.........",
    "....uu...uB.uuuu.Bu...uu....",
    "..uBBBBuuB..uuuu..BuuBBBBu..",
    "uuB....uuu.uu..uu.uuu....Buu",
    "uuB....uuu.uu..uu.uuu....Buu",
    "..uBBBBuuB..uuuu..BuuBBBBu..",
    "....uu...uB.uuuu.Bu...uu....",
    ".........uuB.uu.Buu.........",
    "........u.uB.uu.Bu.u........",
    ".......u..uBu..uBu..u.......",
    "......u...uBu..uBu...u......",
    "..........uBu..uBu..........",
    "...........uB..Bu...........",
    "...........uB..Bu...........",
    "............uBBu............",
    "............uBBu............",
    ".............uu.............",
    ".............uu............."
};
