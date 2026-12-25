#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspctrl.h>
#include <pspgu.h>
#include <pspgum.h>
#include <pspdebug.h>
#include <pspiofilemgr.h>
#include <pspaudio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

PSP_MODULE_INFO("BajaArena", 0, 3, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

#define W 480
#define H 272
#define MAX_SHOTS 24
#define PI 3.14159265f

static unsigned int __attribute__((aligned(16))) list[262144];
typedef struct { unsigned int c; float x,y,z; } V;
typedef struct {
    float x,y,z,yaw,hp,en;
    int punch,cool,dash,block,flash,charging;
    float ox,oz,walk;
} Bot;
typedef struct {
    float x,y,z,vx,vy,vz,r,dmg;
    int owner,life;
} Shot;

static Bot b[2];
static Shot shots[MAX_SHOTS];
static int frameNo=0, screen=0, menu=0, paused=0;
static int wins[2]={0,0}, roundNo=1, matchTime=99, timeTick=0;
static int difficulty=1, arena=0, shake=0, winner=-1, loading=0;
static int lastResult=0;
static int mode=0, selectSide=0, selectedRobot[2]={0,1}, armor[2]={0,0};
static int selectCursor=0, customCursor=0, storyStage=0, tournamentRound=0;
static int trainingHits=0, trainingBest=0, saveLoaded=0, audioReady=0;
static int victoryPose=0, resultTimer=0, soundCooldown=0;
static unsigned int customPalette[6]={0xff18a8d8,0xffd34a27,0xff39b86b,0xffb34de0,0xffd9a52b,0xffc5d5e8};
static const char *robotNames[]={"VANGUARD","TITAN","PHANTOM","BASTION","NOVA","REAPER","OVERLORD","ARES"};
static const char *robotClasses[]={"BALANCED","HEAVY","SPEED","DEFENDER","ENERGY","ASSAULT","BOSS","CHAMPION"};
static const char *menuItems[]={"QUICK MATCH","CHARACTER SELECT","ROBOT GARAGE","STORY MODE","TOURNAMENT","TRAINING","ARENA SELECT","DIFFICULTY","HOW TO PLAY","SAVE / LOAD","QUIT"};
static const char *difficultyNames[]={"ROOKIE","VETERAN","CHAMPION"};
static const char *arenaNames[]={"NEON DOJO","DUSK CITADEL","FROST CORE","MAGMA FORGE","SKY TEMPLE","VOID STATION"};

static short audioSamples[512];
static int audioReady=0, musicPhase=0;
static void sfx(int kind){
    int i;float freq=kind==0?440.0f:kind==1?180.0f:kind==2?720.0f:kind==3?95.0f:560.0f;
    if(!audioReady)return;
    for(i=0;i<512;i++){float env=1.0f-(float)i/512.0f;audioSamples[i]=(short)(sinf(i*freq*6.28318f/44100.0f)*env*4200.0f);}
    sceAudioOutputPannedBlocking(0,PSP_AUDIO_VOLUME_MAX,PSP_AUDIO_VOLUME_MAX,audioSamples);
}
static void musicFrame(void){
    int i;float base=screen==0?110.0f:screen==2?82.0f:98.0f;
    if(!audioReady)return;
    for(i=0;i<512;i++){
        float t=(float)(musicPhase+i);
        float f=base+(sinf(t*6.28318f/44100.0f*0.25f)*18.0f);
        float wave=sinf(t*f*6.28318f/44100.0f)*.55f+
                   sinf(t*(f*1.5f)*6.28318f/44100.0f)*.18f+
                   sinf(t*(f*2.0f)*6.28318f/44100.0f)*.10f;
        audioSamples[i]=(short)(wave*1150.0f);
    }
    musicPhase+=512;
    sceAudioOutputPannedBlocking(0,PSP_AUDIO_VOLUME_MAX/3,PSP_AUDIO_VOLUME_MAX/3,audioSamples);
}
static int exitCb(int a,int c,void*d){sceKernelExitGame();return 0;}
static int cbThread(SceSize n,void*p){
    sceKernelRegisterExitCallback(sceKernelCreateCallback("exit",exitCb,NULL));
    sceKernelSleepThreadCB(); return 0;
}

static void rect(float x,float y,float w,float h,unsigned int c){
    V *v=sceGuGetMemory(2*sizeof(V));
    v[0].c=c;v[0].x=x;v[0].y=y;v[0].z=0;
    v[1].c=c;v[1].x=x+w;v[1].y=y+h;v[1].z=0;
    sceGuDrawArray(GU_SPRITES,GU_COLOR_8888|GU_VERTEX_32BITF|GU_TRANSFORM_2D,2,0,v);
}

/* Compact 5x7 font, drawn directly through GU so it works without assets. */
static const unsigned char font[38][5]={
 {0x3e,0x51,0x49,0x45,0x3e},{0x00,0x42,0x7f,0x40,0x00},
 {0x42,0x61,0x51,0x49,0x46},{0x21,0x41,0x45,0x4b,0x31},
 {0x18,0x14,0x12,0x7f,0x10},{0x27,0x45,0x45,0x45,0x39},
 {0x3c,0x4a,0x49,0x49,0x30},{0x01,0x71,0x09,0x05,0x03},
 {0x36,0x49,0x49,0x49,0x36},{0x06,0x49,0x49,0x29,0x1e},
 {0x7e,0x11,0x11,0x11,0x7e},{0x7f,0x49,0x49,0x49,0x36},
 {0x3e,0x41,0x41,0x41,0x22},{0x7f,0x41,0x41,0x22,0x1c},
 {0x7f,0x49,0x49,0x49,0x41},{0x7f,0x09,0x09,0x09,0x01},
 {0x3e,0x41,0x49,0x49,0x7a},{0x7f,0x08,0x08,0x08,0x7f},
 {0x00,0x41,0x7f,0x41,0x00},{0x20,0x40,0x41,0x3f,0x01},
 {0x7f,0x08,0x14,0x22,0x41},{0x7f,0x40,0x40,0x40,0x40},
 {0x7f,0x02,0x0c,0x02,0x7f},{0x7f,0x04,0x08,0x10,0x7f},
 {0x3e,0x41,0x41,0x41,0x3e},{0x7f,0x09,0x09,0x09,0x06},
 {0x3e,0x41,0x51,0x21,0x5e},{0x7f,0x09,0x19,0x29,0x46},
 {0x46,0x49,0x49,0x49,0x31},{0x01,0x01,0x7f,0x01,0x01},
 {0x3f,0x40,0x40,0x40,0x3f},{0x1f,0x20,0x40,0x20,0x1f},
 {0x3f,0x40,0x38,0x40,0x3f},{0x63,0x14,0x08,0x14,0x63},
 {0x07,0x08,0x70,0x08,0x07},{0x61,0x51,0x49,0x45,0x43},
 {0x00,0x00,0x00,0x00,0x00},{0x08,0x08,0x08,0x08,0x08}
};
static int glyph(char c){
    if(c>='0'&&c<='9')return c-'0';
    if(c>='A'&&c<='Z')return 10+c-'A';
    if(c=='-')return 37;
    return 36;
}
static void text(float x,float y,const char*s,unsigned int col,int scale){
    int i,j,k;
    for(i=0;s[i];i++){
        int g=glyph(s[i]);
        for(j=0;j<5;j++)for(k=0;k<7;k++)
            if(font[g][j]&(1<<k))rect(x+i*6*scale+j*scale,y+k*scale,scale,scale,col);
    }
}
static void centerText(float y,const char*s,unsigned int c,int scale){
    int width=(int)strlen(s)*6*scale;
    text((W-width)/2,y,s,c,scale);
}
static void panel(float x,float y,float w,float h){
    rect(x+3,y+3,w,h,0x99000000);
    rect(x,y,w,h,0xee111827);
    rect(x,y,w,2,0xff23d9ff);
    rect(x,y+h-2,w,2,0xffb02cff);
}
static void bar(float x,float y,float w,float h,float value,unsigned int color){
    rect(x,y,w,h,0xff171923);
    rect(x+2,y+2,(w-4)*fmaxf(0,fminf(1,value)),h-4,color);
}
static void box3(float x,float y,float z,float w,float h,float d,unsigned int col){
    static const char idx[36]={0,1,2,2,1,3,4,6,5,5,6,7,0,4,1,1,4,5,2,3,6,6,3,7,0,2,4,4,2,6,1,5,3,3,5,7};
    V*v=sceGuGetMemory(36*sizeof(V));int i;
    for(i=0;i<36;i++){
        int k=idx[i],face=i/6;unsigned int shade=face==3?255:face==2?110:160+face*15;
        unsigned int r=(col&255)*shade/255,g=((col>>8)&255)*shade/255,bl=((col>>16)&255)*shade/255;
        v[i].c=0xff000000|(bl<<16)|(g<<8)|r;
        v[i].x=x+((k&1)?w:-w)/2;v[i].y=y+((k&2)?h:-h)/2;v[i].z=z+((k&4)?d:-d)/2;
    }
    sceGumDrawArray(GU_TRIANGLES,GU_COLOR_8888|GU_VERTEX_32BITF|GU_TRANSFORM_3D,36,0,v);
}
static void place(float x,float y,float z,float yaw){
    ScePspFVector3 p={x,y,z};sceGumMatrixMode(GU_MODEL);sceGumLoadIdentity();
    sceGumTranslate(&p);sceGumRotateY(yaw);
}
static void glow(int on){
    if(on){sceGuEnable(GU_BLEND);sceGuBlendFunc(GU_ADD,GU_FIX,GU_FIX,0x00999999,0x00ffffff);sceGuDepthMask(GU_TRUE);}
    else{sceGuDisable(GU_BLEND);sceGuDepthMask(GU_FALSE);}
}
static unsigned int playerColor(int id){
    static const unsigned int base[8]={0xff18a8d8,0xff65717f,0xff3d3ee0,0xff278b63,0xffb34de0,0xffbd4938,0xff29243d,0xffd0a22b};
    unsigned int c=customPalette[(selectedRobot[id]+armor[id])%6];
    if(armor[id]==0)c=base[selectedRobot[id]%8];
    return c;
}
static unsigned int trimColor(int id){
    static const unsigned int trim[8]={0xff55f4ff,0xffffc34a,0xffe4f0ff,0xff78ffc1,0xffff78e8,0xffff7650,0xffb02cff,0xffffff70};
    return armor[id]?customPalette[(armor[id]+2)%6]:trim[selectedRobot[id]%8];
}

static void robot(Bot*r,int id){
    unsigned int col=playerColor(id),trim=trimColor(id),metal=0xffb8c4d0,dark=0xff202633;
    float moved=fabsf(r->x-r->ox)+fabsf(r->z-r->oz),swing,bob,reach=r->punch>8?0.9f:0;
    int side;r->ox=r->x;r->oz=r->z;
    if(moved>.01f&&r->y<.1f)r->walk+=.3f;
    swing=moved>.01f&&r->y<.1f?sinf(r->walk)*.25f:0;
    bob=sinf(frameNo*.08f)*.04f;if(r->flash)col=trim=0xffffffff;
    place(r->x,.02f,r->z,r->yaw);box3(0,0,0,1.5f-r->y*.1f,.02f,1.1f,0xff10131a);
    place(r->x,r->y,r->z,r->yaw);
    for(side=-1;side<=1;side+=2){
        float f=swing*side;
        box3(side*.33f,.12f,f+.1f,.45f,.24f,.65f,col);
        box3(side*.32f,.45f,f*.7f,.28f,.5f,.32f,metal);
        box3(side*.32f,.68f,f*.5f+.1f,.36f,.22f,.36f,trim);
        box3(side*.28f,.9f,f*.3f,.34f,.35f,.4f,dark);
    }
    box3(0,1.1f+bob,0,.75f,.25f,.5f,metal);
    box3(0,1.35f+bob,0,.6f,.3f,.45f,dark);
    box3(0,1.75f+bob,0,1.15f,.6f,.7f,col);
    box3(0,1.6f+bob,.36f,.6f,.2f,.08f,trim);
    box3(0,1.82f+bob,.38f,.24f,.24f,.06f,0xff80ffff);
    box3(0,2.32f+bob,0,.46f,.42f,.46f,metal);
    box3(0,2.56f+bob,0,.52f,.14f,.52f,col);
    box3(0,2.34f+bob,.25f,.36f,.1f,.04f,0xff30ffff);
    box3(0,2.72f+bob,.1f,.08f,.3f,.3f,trim);
    /* Layered chest armor, reactor core, vents and shoulder insignia. */
    box3(0,1.78f+bob,.365f,.48f,.34f,.055f,trim);
    box3(0,1.78f+bob,.402f,.22f,.19f,.035f,0xffd9fbff);
    box3(0,1.28f+bob,.27f,.42f,.10f,.06f,dark);
    box3(-.16f,1.28f+bob,.31f,.055f,.055f,.025f,0xff36dfff);
    box3( .00f,1.28f+bob,.31f,.055f,.055f,.025f,0xff36dfff);
    box3( .16f,1.28f+bob,.31f,.055f,.055f,.025f,0xff36dfff);
    for(side=-1;side<=1;side+=2){
        float e=side>0?reach:0;
        box3(side*.82f,1.95f+bob,0,.55f,.42f,.65f,col);
        box3(side*.82f,2.18f+bob,0,.45f,.08f,.55f,trim);
        box3(side*1.02f,1.94f+bob,.20f,.12f,.22f,.12f,0xffe6f4ff);
        box3(side*.85f,1.55f+bob,e*.4f,.24f,.45f,.28f+e*.6f,metal);
        box3(side*.87f,1.15f+bob+e*.6f,e,.38f,.55f-e*.2f,.42f+e*.4f,col);
        box3(side*.87f,.82f+bob+e*.8f,e*1.4f,.28f,.22f,.3f,dark);
        box3(side*.3f,1.75f+bob,-.5f,.32f,.75f,.3f,dark);
    }
    glow(1);
    if(r->y>.1f||r->dash){float len=.5f+(frameNo%3)*.15f;
        for(side=-1;side<=1;side+=2){box3(side*.3f,1.3f-len/2,-.5f,.22f,len,.22f,0xff1070ff);}}
    if(r->charging)for(side=0;side<8;side++){float t=side*.785f+frameNo*.1f;float h=((frameNo*3+side*11)%40)/14.0f;box3(cosf(t),h,sinf(t),.1f,.6f,.1f,0xff30d0ff);}
    if(r->block)box3(0,1.4f,.85f,1.8f,2,.06f,0xff804020);
    glow(0);
}
static void scenery(void){
    int i,j;unsigned int floor=arena==0?0xff30202c:arena==1?0xff29243c:arena==2?0xff183040:
        arena==3?0xff4b241b:arena==4?0xff34334f:0xff171d36;
    place(0,0,0,0);box3(0,-1.2f,0,70,.2f,70,0xff111522);
    for(i=0;i<8;i++)for(j=0;j<8;j++)
        box3(i*3.2f-11.2f,-.25f,j*3.2f-11.2f,3.05f,.5f,3.05f,(i+j)&1?floor:0xff4a4658);
    box3(0,-.4f,0,25.5f,.5f,25.5f,arena==2?0xff28aacc:arena==3?0xffdf5425:arena==4?0xffb8a4ff:arena==5?0xff792cff:0xffc0a000);
    /* Arena pylons, light strips and raised perimeter details. */
    for(i=0;i<8;i++){
        float a=i*.785398f;
        place(cosf(a)*11,-.05f,sinf(a)*11,-a);
        box3(0,1.2f,0,.55f,2.4f,.55f,arena==3?0xffff5b25:arena==2?0xff6cecff:0xff9b66ff);
        box3(0,2.45f,0,.9f,.12f,.9f,arena==4?0xffeee0ff:0xff31dfff);
    }
    for(i=0;i<24;i++){
        float t=i*.2618f,h=4+(i*7)%9;place(cosf(t)*25,-1,sinf(t)*25,1.5708f-t);
        box3(0,h/2,0,3.5f,h,3,i&1?0xff503028:0xff402430);
        box3(0,h+.15f,0,3.6f,.2f,3.1f,i%3?0xffff40c0:0xffffd020);
        for(j=1;j<h-1;j+=2)box3((i+j)%3-1.0f,j,-1.55f,.6f,.7f,.05f,0xff60e0ff);
    }
}
static void sky(void){
    int i; sceGuDisable(GU_DEPTH_TEST);
    for(i=0;i<17;i++)rect(0,i*16,W,16,0xff000000|((40+i*5)<<16)|((8+i*4)<<8)|(25+i*12));
    for(i=0;i<55;i++)rect((i*97)%W,(i*53)%105,2,2,0xffffffff);
    sceGuEnable(GU_DEPTH_TEST);
}
static void resetRound(void){
    int i;for(i=0;i<2;i++){Bot n;memset(&n,0,sizeof(n));n.x=0;n.z=i?6:-6;n.hp=100;n.en=30;b[i]=n;}
    if(mode==1){b[1].hp=120;b[1].en=70;}
    if(mode==2 && storyStage>=4){b[1].hp=180;b[1].en=100;selectedRobot[1]=6;}

    for(i=0;i<MAX_SHOTS;i++)shots[i].life=0;
    matchTime=99;timeTick=0;winner=-1;shake=0;
}
static void startMatch(void){wins[0]=wins[1]=0;roundNo=1;resetRound();screen=2;paused=0;resultTimer=0;victoryPose=0;}
static void saveProgress(void){
    SceUID fd;
    sceIoMkdir("ms0:/PSP/SAVEDATA/BAJAARENA",0777);
    fd=sceIoOpen("ms0:/PSP/SAVEDATA/BAJAARENA/progress.dat",PSP_O_WRONLY|PSP_O_CREAT|PSP_O_TRUNC,0777);
    if(fd>=0){int data[8]={storyStage,tournamentRound,selectedRobot[0],armor[0],difficulty,arena,trainingBest,1};sceIoWrite(fd,data,sizeof(data));sceIoClose(fd);}
}
static void loadProgress(void){
    SceUID fd;
    sceIoMkdir("ms0:/PSP/SAVEDATA/BAJAARENA",0777);
    fd=sceIoOpen("ms0:/PSP/SAVEDATA/BAJAARENA/progress.dat",PSP_O_RDONLY,0777);
    if(fd>=0){int data[8]={0};int n=sceIoRead(fd,data,sizeof(data));sceIoClose(fd);
        if(n==(int)sizeof(data)){storyStage=data[0];tournamentRound=data[1];selectedRobot[0]=data[2]%8;armor[0]=data[3]%6;difficulty=data[4]%3;arena=data[5]%6;trainingBest=data[6];saveLoaded=1;}}
}
static void startMode(int newMode){
    mode=newMode;wins[0]=wins[1]=0;roundNo=1;
    if(mode==2){if(storyStage>7)storyStage=0;selectedRobot[1]=(storyStage>=4)?6:(storyStage+1)%6;arena=storyStage%6;}
    else if(mode==3){selectedRobot[1]=(tournamentRound+2)%6;arena=(tournamentRound+1)%6;}
    else selectedRobot[1]=(selectedRobot[0]+1)%8;
    resetRound();screen=2;paused=0;resultTimer=0;
}

static void hurt(Bot*t,float dmg){t->hp-=t->block?dmg*.2f:dmg;t->flash=6;shake=5;if(t->hp<0)t->hp=0;}
static void fire(int who,int big){
    Bot*a=&b[who],*t=&b[1-who];float cost=big?100:15;
    float dx=t->x-a->x,dy=t->y-a->y,dz=t->z-a->z;
    float len=sqrtf(dx*dx+dy*dy+dz*dz)+.001f,spd=big?.3f:.45f;int i;
    if(a->cool||a->en<cost)return;
    for(i=0;i<MAX_SHOTS;i++)if(!shots[i].life){
        Shot n={a->x,a->y+1.4f,a->z,dx/len*spd,dy/len*spd,dz/len*spd,big?1.8f:.4f,big?40:6,who,90};
        shots[i]=n;a->en-=cost;a->cool=big?60:18;return;
    }
}
static void punch(int who){
    Bot*a=&b[who],*t=&b[1-who];float dx=t->x-a->x,dy=t->y-a->y,dz=t->z-a->z;
    if(a->cool)return;a->punch=16;a->cool=20;
    if(dx*dx+dy*dy+dz*dz<5){hurt(t,7);a->en+=5;if(who==0 && mode==1)trainingHits++;}
}
static void moveBot(Bot*a,float mx,float mz,int jump){
    float spd=a->dash?.45f:a->block?.05f:.14f;
    a->x+=mx*spd;a->z+=mz*spd;a->y+=jump?.14f:-.1f;
    if(a->y<0)a->y=0;if(a->y>7)a->y=7;
    if(a->x< -12)a->x=-12;if(a->x>12)a->x=12;
    if(a->z< -12)a->z=-12;if(a->z>12)a->z=12;
    if(a->en>100)a->en=100;if(a->punch)a->punch--;if(a->cool)a->cool--;
    if(a->dash)a->dash--;if(a->flash)a->flash--;
}
static void updateGame(SceCtrlData*p,unsigned int hit){
    Bot*me=&b[0],*ai=&b[1];float dx=ai->x-me->x,dz=ai->z-me->z;
    float dist=sqrtf(dx*dx+dz*dz)+.001f,fx=dx/dist,fz=dz/dist;
    float ax=(p->Lx-128)/128.0f,ay=(128-p->Ly)/128.0f;int i,charge;
    if(fabsf(ax)<.25f)ax=0;if(fabsf(ay)<.25f)ay=0;
    me->yaw=atan2f(dx,dz);ai->yaw=atan2f(-dx,-dz);
    me->block=(p->Buttons&PSP_CTRL_RTRIGGER)!=0;
    charge=(p->Buttons&PSP_CTRL_LTRIGGER)&&!me->block;me->charging=charge;
    if(charge)me->en+=.6f;
    if(hit&PSP_CTRL_TRIANGLE)fire(0,charge&&me->en>=100);
    if((hit&PSP_CTRL_SQUARE)&&!me->block)punch(0);
    if(hit&PSP_CTRL_CIRCLE)me->dash=10;
    moveBot(me,charge?0:fx*ay-fz*ax,charge?0:fz*ay+fx*ax,p->Buttons&PSP_CTRL_CROSS);
    {
        int chance=difficulty==0?9:difficulty==1?15:23;
        ai->block=dist<3&&rand()%100<chance;
        charge=ai->en<(difficulty==2?45:30)&&dist>4;ai->charging=charge;
        if(charge)ai->en+=.5f;
        if(!ai->block&&dist<2.3f&&rand()%100<(difficulty==0?3:difficulty==1?5:8))punch(1);
        if(dist>4&&rand()%100<(difficulty==0?1:difficulty==1?2:4))fire(1,ai->en>=100);
        if(rand()% (difficulty==2?100:200)==0)ai->dash=10;
        i=(!charge&&dist>2)?1:0;
        moveBot(ai,-fx*i*(difficulty==2?.75f:.6f),-fz*i*(difficulty==2?.75f:.6f),me->y>ai->y+.3f);
    }
    for(i=0;i<MAX_SHOTS;i++)if(shots[i].life){
        Bot*t=&b[1-shots[i].owner];float ex,ey,ez,rr=shots[i].r+.8f;
        shots[i].x+=shots[i].vx;shots[i].y+=shots[i].vy;shots[i].z+=shots[i].vz;shots[i].life--;
        ex=t->x-shots[i].x;ey=t->y+1.4f-shots[i].y;ez=t->z-shots[i].z;
        if(ex*ex+ey*ey+ez*ez<rr*rr){hurt(t,shots[i].dmg);shots[i].life=0;}
    }
    if(++timeTick>=60){timeTick=0;if(matchTime>0)matchTime--;}
    if(me->hp<=0||ai->hp<=0||matchTime<=0){
        if(me->hp>ai->hp)winner=0;else if(ai->hp>me->hp)winner=1;else winner=2;
        if(winner<2)wins[winner]++;
        if(mode==1 && trainingHits>trainingBest)trainingBest=trainingHits;
        lastResult=winner;resultTimer=0;screen=3;sfx(winner==0?4:1);
    }
}
static void drawTrainingHUD(void);
static void drawHUD(void){
    char buf[40];int i;
    sceGuDisable(GU_DEPTH_TEST);
    panel(8,7,205,43);panel(267,7,205,43);
    text(16,13,"PLAYER 1",0xffffffff,1);text(276,13,"CPU RIVAL",0xffffffff,1);
    bar(16,25,188,10,b[0].hp/100,0xff35df79);bar(276,25,188,10,b[1].hp/100,0xffef654f);
    bar(16,39,188,6,b[0].en/100,0xff31dfff);bar(276,39,188,6,b[1].en/100,0xffffc34a);
    panel(207,7,66,43);sprintf(buf,"%02d",matchTime);centerText(15,buf,0xffffffff,2);
    sprintf(buf,"%d - %d",wins[0],wins[1]);centerText(35,buf,0xff50eaff,1);
    text(10,253,"L CHARGE  TRIANGLE BLAST  SQUARE PUNCH  CIRCLE DASH",0xffdbe8ff,1);
    text(10,263,"R BLOCK   X JUMP   START PAUSE",0xffdbe8ff,1);
    for(i=0;i<2;i++)if(b[i].flash)rect(i?460:10,57,8,8,0xffffffff);
    sceGuEnable(GU_DEPTH_TEST);
}
static void drawWorld(void){
    float dx=b[1].x-b[0].x,dz=b[1].z-b[0].z,d=sqrtf(dx*dx+dz*dz)+.001f;
    ScePspFVector3 eye={b[0].x-dx/d*7,b[0].y+4.5f,b[0].z-dz/d*7};
    ScePspFVector3 at={b[1].x,(b[0].y+b[1].y)/2+1,b[1].z},up={0,1,0};
    int i,j;
    sceGuClearColor(0xff402010);sceGuClearDepth(0);sceGuClear(GU_COLOR_BUFFER_BIT|GU_DEPTH_BUFFER_BIT);
    sky();sceGuEnable(GU_DEPTH_TEST);
    sceGumMatrixMode(GU_PROJECTION);sceGumLoadIdentity();sceGumPerspective(60,16.0f/9.0f,.5f,100);
    sceGumMatrixMode(GU_VIEW);sceGumLoadIdentity();sceGumLookAt(&eye,&at,&up);
    scenery();robot(&b[0],0);robot(&b[1],1);glow(1);
    for(i=0;i<MAX_SHOTS;i++)if(shots[i].life){
        unsigned int col=shots[i].owner?0xff2030ff:0xffff9020;
        for(j=0;j<4;j++){float r=shots[i].r*(1-j*.18f);
            place(shots[i].x-shots[i].vx*j,shots[i].y-shots[i].vy*j,shots[i].z-shots[i].vz*j,frameNo*.4f+j);
            box3(0,0,0,r,r,r,col);if(!j)box3(0,0,0,r*1.7f,r*.5f,r*1.7f,col);}
    }
    glow(0);drawHUD();drawTrainingHUD();
}
static void begin2D(void){
    sceGuClearColor(0xff090d19);sceGuClearDepth(0);sceGuClear(GU_COLOR_BUFFER_BIT|GU_DEPTH_BUFFER_BIT);
    sceGuDisable(GU_DEPTH_TEST);sceGumMatrixMode(GU_PROJECTION);sceGumLoadIdentity();
    sceGumOrtho(0,W,H,0,-1,1);sceGumMatrixMode(GU_VIEW);sceGumLoadIdentity();
    sceGumMatrixMode(GU_MODEL);sceGumLoadIdentity();
}
static void drawMenu(void){
    int i;char buf[64];begin2D();
    for(i=0;i<18;i++)rect(0,i*16,W,16,0xff000000|((8+i*2)<<16)|((15+i*2)<<8)|(35+i*4));
    for(i=0;i<36;i++){int x=(i*71+frameNo/3)%W,y=(i*43)%H;rect(x,y,2,2,0xff50cfff);}
    panel(35,12,410,248);centerText(21,"BAJA ARENA",0xff4ceaff,4);
    centerText(54,"MECH COMBAT CHAMPIONSHIP",0xffd7eaff,1);
    for(i=0;i<11;i++){
        unsigned int c=i==menu?0xff35dfff:0xffaabbd0;
        if(i==menu)rect(78,76+i*15,324,14,0xff263d58);
        text(91,79+i*15,menuItems[i],c,1);
    }
    text(295,86,"PILOT",0xff9bb8d5,1);text(295,101,robotNames[selectedRobot[0]],0xffffffff,1);
    rect(295,117,95,25,playerColor(0));rect(295,117,95,3,trimColor(0));
    sprintf(buf,"ARENA %d/6",arena+1);text(295,153,buf,0xffd4eaff,1);
    sprintf(buf,"CPU %s",difficultyNames[difficulty]);text(295,168,buf,0xffd4eaff,1);
    sprintf(buf,"STORY %d/8",storyStage);text(295,183,buf,0xffd4eaff,1);
    text(295,215,saveLoaded?"SAVE DATA OK":"NO SAVE LOADED",0xff7eabc9,1);
    centerText(245,"DPAD SELECT   X CONFIRM   START QUICK MATCH",0xff6d91b4,1);
}
static void drawLoading(int progress){
    int i;char buf[32];begin2D();
    for(i=0;i<17;i++)rect(0,i*16,W,16,0xff000000|((12+i*2)<<16)|((12+i*2)<<8)|(28+i*5));
    centerText(75,"BAJA ARENA",0xff48dfff,4);
    centerText(112,"INITIALIZING COMBAT SYSTEMS",0xffd9eaff,1);
    rect(74,151,332,18,0xff27364a);rect(77,154,326*progress/100,12,0xff24d8ff);
    sprintf(buf,"%d%%",progress);centerText(179,buf,0xffffffff,2);
    centerText(224,"LOADING ARENA  PILOTS  EFFECTS  AI",0xff8fa9c8,1);
}
static void drawHelp(void){
    begin2D();panel(35,25,410,222);centerText(42,"COMBAT GUIDE",0xff4ceaff,3);
    text(65,90,"LEFT ANALOG   MOVE / STRAFE",0xffffffff,1);
    text(65,108,"X              JUMP",0xffffffff,1);
    text(65,126,"SQUARE         MELEE PUNCH",0xffffffff,1);
    text(65,144,"TRIANGLE       ENERGY BLAST",0xffffffff,1);
    text(65,162,"HOLD L         CHARGE ENERGY",0xffffffff,1);
    text(65,180,"CIRCLE         QUICK DASH",0xffffffff,1);
    text(65,198,"R              GUARD / REDUCE DAMAGE",0xffffffff,1);
    centerText(226,"O OR X TO RETURN",0xff4ceaff,1);
}
static void drawOverlay(void){
    begin2D();panel(105,55,270,162);
    if(paused){centerText(72,"PAUSED",0xff4ceaff,3);centerText(119,"START  RESUME",0xffffffff,1);centerText(143,"SQUARE  RESTART ROUND",0xffffffff,1);centerText(167,"CIRCLE  MAIN MENU",0xffffffff,1);}
    else {centerText(73,"ROUND COMPLETE",0xff4ceaff,2);
        if(winner==2)centerText(112,"DRAW",0xffffffff,3);
        else centerText(112,winner==0?"PLAYER 1 WINS":"CPU WINS",0xffffffff,3);
        centerText(151,"X NEXT ROUND",0xff50eaff,1);centerText(171,"O MAIN MENU",0xffd6eaff,1);}
}

static void drawRosterCard(int x,int y,int id,int active){
    unsigned int edge=active?0xff35dfff:0xff59677e;
    panel(x,y,126,65);rect(x,y,126,2,edge);
    rect(x+12,y+12,34,34,playerColor(id));
    rect(x+17,y+17,24,5,trimColor(id));
    rect(x+23,y+24,12,12,0xff202633);
    text(x+52,y+13,robotNames[id],0xffffffff,1);
    text(x+52,y+28,robotClasses[id],0xffa9c9e8,1);
    text(x+12,y+51,id==6?"BOSS FRAME":"COMBAT FRAME",0xff6f9ab9,1);
}
static void drawCharacterSelect(void){
    int i;begin2D();panel(18,15,444,242);centerText(25,"PILOT AND MECH SELECT",0xff4ceaff,2);
    for(i=0;i<8;i++)drawRosterCard(30+(i%3)*140,58+(i/3)*68,i,i==selectedRobot[0]);
    text(32,226,"PILOT 1",0xffffffff,1);text(90,226,robotNames[selectedRobot[0]],0xff4ceaff,1);
    text(250,226,"ARMOR",0xffffffff,1);rect(294,222,24,12,playerColor(0));rect(294,222,24,2,trimColor(0));
    centerText(244,"DPAD PICK   L / R ARMOR   X CONFIRM   O BACK",0xffb9d4ef,1);
}
static void drawGarage(void){
    int i;begin2D();panel(30,18,420,235);centerText(29,"ROBOT GARAGE",0xff4ceaff,3);
    panel(60,72,155,130);rect(104,96,66,66,playerColor(0));rect(112,108,50,12,trimColor(0));
    text(240,82,robotNames[selectedRobot[0]],0xffffffff,2);
    text(240,108,"ARMOR PALETTE",0xff4ceaff,1);
    for(i=0;i<6;i++){rect(240+i*29,128,23,23,customPalette[i]);if(i==armor[0])rect(239+i*29,126,25,2,0xffffffff);}
    text(240,166,"LEFT / RIGHT CHANGE COLOR",0xffd2e4f6,1);
    text(240,183,"UP / DOWN CHANGE ROBOT",0xffd2e4f6,1);
    centerText(226,"X SAVE LOADOUT   O BACK",0xff6d91b4,1);
}
static void drawModeSelect(void){
    begin2D();panel(45,32,390,205);centerText(48,"CHOOSE GAME MODE",0xff4ceaff,3);
    centerText(101,"STORY  -  CAMPAIGN AND BOSS FIGHTS",0xffffffff,1);
    centerText(127,"TOURNAMENT  -  SURVIVE THE BRACKET",0xffffffff,1);
    centerText(153,"TRAINING  -  PRACTICE AND TEST DAMAGE",0xffffffff,1);
    centerText(179,"QUICK MATCH  -  SINGLE BATTLE",0xffffffff,1);
    centerText(211,"SELECT MODE FROM MAIN MENU",0xff8fa9c8,1);
}
static void drawTrainingHUD(void){
    char buf[40];if(mode!=3)return;
    sprintf(buf,"TRAINING HITS: %d",trainingHits);panel(165,58,150,25);text(178,67,buf,0xffffffff,1);
}
static void drawResultCinematic(void){
    int pulse=(frameNo/8)%2;begin2D();panel(55,35,370,205);
    centerText(51,winner==2?"TIME UP - DRAW":"BATTLE COMPLETE",0xff4ceaff,3);
    centerText(99,winner==0?"VICTORY":winner==1?"DEFEAT":"DRAW",winner==0?0xff55ff9a:winner==1?0xffff7650:0xffffffff,4);
    if(pulse)centerText(151,winner==0?"CHAMPION PERFORMANCE":"RETURN TO THE ARENA",0xffffffff,1);
    centerText(180,"X CONTINUE    O MAIN MENU",0xffa9d5ff,1);
    if(mode==2){char q[48];sprintf(q,"STORY CHAPTER %d / 8",storyStage+1);centerText(203,q,0xff9cb6d5,1);}
    if(mode==3){char q[48];sprintf(q,"TOURNAMENT ROUND %d",tournamentRound+1);centerText(203,q,0xff9cb6d5,1);}
}

static void present(void){
    sceGuFinish();sceGuSync(0,0);sceDisplayWaitVblankStart();sceGuSwapBuffers();
}
int main(void){
    SceCtrlData pad;unsigned int old=0;int th=sceKernelCreateThread("cb",cbThread,0x11,0xFA0,0,0),i;
    if(th>=0)sceKernelStartThread(th,0,0);
    sceGuInit();sceGuStart(GU_DIRECT,list);
    sceGuDrawBuffer(GU_PSM_8888,(void*)0,512);sceGuDispBuffer(W,H,(void*)0x88000,512);
    sceGuDepthBuffer((void*)0x110000,512);sceGuOffset(2048-240,2048-136);
    sceGuViewport(2048,2048,W,H);sceGuDepthRange(65535,0);
    sceGuScissor(0,0,W,H);sceGuEnable(GU_SCISSOR_TEST);sceGuEnable(GU_CLIP_PLANES);
    sceGuDepthFunc(GU_GEQUAL);sceGuShadeModel(GU_SMOOTH);sceGuFinish();sceGuSync(0,0);
    sceDisplayWaitVblankStart();sceGuDisplay(GU_TRUE);
    sceCtrlSetSamplingCycle(0);sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    srand(0xBADA);resetRound();
#ifdef BAJA_AUDIO
    if(sceAudioChReserve(0,512,PSP_AUDIO_FORMAT_MONO)>=0)audioReady=1;
#endif
    loadProgress();
    /* Real rendered startup sequence rather than a blank boot. */
    for(i=0;i<=100;i+=2){sceGuStart(GU_DIRECT,list);drawLoading(i);present();}
    screen=0;
    for(;;){
        unsigned int hit;sceCtrlReadBufferPositive(&pad,1);hit=pad.Buttons&~old;old=pad.Buttons;frameNo++;
        if(screen==0){
            if(hit&PSP_CTRL_UP)menu=(menu+10)%11;
            if(hit&PSP_CTRL_DOWN)menu=(menu+1)%11;
            if(hit&PSP_CTRL_START){startMode(0);sfx(0);}
            if(hit&PSP_CTRL_CROSS){
                sfx(2);
                if(menu==0)startMode(0);
                else if(menu==1)screen=5;
                else if(menu==2)screen=6;
                else if(menu==3)startMode(2);
                else if(menu==4)startMode(3);
                else if(menu==5)startMode(1);
                else if(menu==6)arena=(arena+1)%6;
                else if(menu==7)difficulty=(difficulty+1)%3;
                else if(menu==8)screen=1;
                else if(menu==9){loadProgress();if(!saveLoaded)saveProgress();}
                else sceKernelExitGame();
            }
        }else if(screen==1){if(hit&(PSP_CTRL_CROSS|PSP_CTRL_CIRCLE|PSP_CTRL_START))screen=0;}
        else if(screen==5){
            if(hit&PSP_CTRL_LEFT)selectedRobot[0]=(selectedRobot[0]+7)%8;
            if(hit&PSP_CTRL_RIGHT)selectedRobot[0]=(selectedRobot[0]+1)%8;
            if(hit&PSP_CTRL_UP)selectedRobot[0]=(selectedRobot[0]+5)%8;
            if(hit&PSP_CTRL_DOWN)selectedRobot[0]=(selectedRobot[0]+3)%8;
            if(hit&PSP_CTRL_LTRIGGER)armor[0]=(armor[0]+5)%6;
            if(hit&PSP_CTRL_RTRIGGER)armor[0]=(armor[0]+1)%6;
            if(hit&PSP_CTRL_CROSS){screen=0;saveProgress();}
            if(hit&PSP_CTRL_CIRCLE)screen=0;
        }else if(screen==6){
            if(hit&PSP_CTRL_LEFT)armor[0]=(armor[0]+5)%6;
            if(hit&PSP_CTRL_RIGHT)armor[0]=(armor[0]+1)%6;
            if(hit&PSP_CTRL_UP)selectedRobot[0]=(selectedRobot[0]+7)%8;
            if(hit&PSP_CTRL_DOWN)selectedRobot[0]=(selectedRobot[0]+1)%8;
            if(hit&PSP_CTRL_CROSS){saveProgress();screen=0;}
            if(hit&PSP_CTRL_CIRCLE)screen=0;
        }else if(screen==2){
            if(hit&PSP_CTRL_START)paused=!paused;
            if(paused){
                if(hit&PSP_CTRL_SQUARE)resetRound();
                if(hit&PSP_CTRL_CIRCLE){screen=0;paused=0;}
            }else {
                if(mode==1 && (hit&PSP_CTRL_SQUARE))trainingHits++;
                updateGame(&pad,hit);
            }
        }else if(screen==3){
            if(hit&PSP_CTRL_CIRCLE){screen=0;paused=0;}
            else if(hit&PSP_CTRL_CROSS){
                if(mode==2){
                    if(winner==0){storyStage++;if(storyStage>7)storyStage=0;saveProgress();}
                    else if(storyStage>0)storyStage--;
                    startMode(2);
                }else if(mode==1){
                    if(trainingHits>trainingBest)trainingBest=trainingHits;
                    resetRound();screen=2;
                }else if(mode==3){
                    tournamentRound++;if(tournamentRound>=5){tournamentRound=0;screen=4;saveProgress();}
                    else startMode(3);
                }else if(wins[0]>=2||wins[1]>=2){screen=4;saveProgress();}
                else{roundNo++;resetRound();screen=2;}
            }
        }else if(screen==4){
            if(hit&(PSP_CTRL_CROSS|PSP_CTRL_START|PSP_CTRL_CIRCLE)){screen=0;menu=0;}
        }
        sceGuStart(GU_DIRECT,list);
        if(screen==0)drawMenu();
        else if(screen==1)drawHelp();
        else if(screen==2){drawWorld();if(paused)drawOverlay();}
        else if(screen==3)drawResultCinematic();
        else if(screen==5)drawCharacterSelect();
        else if(screen==6)drawGarage();
        else if(screen==4){begin2D();panel(60,55,360,160);centerText(82,"CHAMPIONSHIP COMPLETE",0xff4ceaff,3);
            centerText(130,"YOUR MECH IS THE ARENA CHAMPION",0xffffffff,1);
            centerText(175,"X RETURN TO MAIN MENU",0xff50eaff,1);}
        present();
    }
    return 0;
}
