#pragma once
/* One tick is 1/60 s on both platforms. Keep the impact in the same
   PCM buffer as the report so a busy event loop cannot delay the splash. */
enum { FlightTicks=26, ShotTicks=48, ShotRate=22050, ShotFrames=ShotRate*ShotTicks/60 };
static short shotPCM[ShotFrames*2];
static int decay(int wave,int i,int length){
    if(i<0||i>=length)return 0;
    return wave*(length-i)/length;
}
static void makeShot(void){
    unsigned noise=17,phase=0;
    int bass=0,spray=0;
    for(int i=0;i<ShotFrames;i++){
        noise=noise*1664525u+1013904223u;
        int n=(int)(noise>>16)-32768;
        bass+=(n-bass)/16;
        spray+=(n-spray)/3;
        phase+=155+decay(245,i,3800);
        int thud=magnitude((int)(phase&65535)-32768)-16384;
        int s=decay(n/4,i,750)+decay(bass,i,7800)+decay(thud*2/3,i,6200);
        int j=i-ShotRate*FlightTicks/60;
        s+=decay(spray/2,j,6800)+decay(bass,j,3700);
        if(s>30000)s=30000;
        if(s< -30000)s=-30000;
        shotPCM[2*i]=shotPCM[2*i+1]=(short)s;
    }
}

enum { MasonryFX, CannonFX, SurfFX };
enum { StoneTicks=21, SurfTicks=90, StoneFrames=ShotRate*StoneTicks/60, SurfFrames=ShotRate*SurfTicks/60 };
static short stonePCM[2*StoneFrames],surfPCM[2*SurfFrames];
typedef struct {short *pcm;int frames,ticks;} HarborClip;
static const HarborClip clips[]={
    {stonePCM,StoneFrames,StoneTicks},{shotPCM,ShotFrames,ShotTicks},{surfPCM,SurfFrames,SurfTicks}
};
static int effect,flash,soundMuted;
static unsigned effectNumber;
static void beginEffect(int kind){
    effect=kind;flash=1;effectNumber++;
}
static void animateEffect(unsigned ticks){
    if(flash)flash=ticks<(unsigned)clips[effect].ticks?(int)ticks+1:0;
}
static void makeSounds(void){
    makeShot();
    unsigned noise=205;
    int low=0,mid=0;
    for(int i=0;i<SurfFrames;i++){
        noise=noise*1664525u+1013904223u;
        int n=(int)(noise>>16)-32768;
        low+=(n-low)/32;
        mid+=(n-mid)/5;
        /* The first crest rolls in, then a smaller wash recedes. */
        int peak=SurfFrames*2/5;
        int swell=i<peak?i*256/peak:(SurfFrames-1-i)*256/(SurfFrames-peak);
        int hiss=decay(110,i-peak,SurfFrames/3);
        int s=((low+mid/2)*swell+(n/3)*hiss)/256;
        if(s>29000)s=29000;
        if(s< -29000)s=-29000;
        surfPCM[2*i]=surfPCM[2*i+1]=(short)s;
        if(i<StoneFrames){
            /* A short scrape, a pitched knock at contact, then loose chips. */
            int t=i-ShotRate*5/60;
            int knock=magnitude((int)((i*570u)&65535)-32768)-16384;
            int hit=decay(mid/3,i,1800)+decay(n/4,t,720)+decay(knock,t,2300)
                   +decay(mid/2,t-1350,980)+decay(n/6,t-2840,700);
            stonePCM[2*i]=stonePCM[2*i+1]=(short)hit;
        }
    }
}
