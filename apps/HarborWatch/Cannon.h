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
