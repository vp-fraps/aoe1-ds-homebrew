// Short mono effects only. All user samples stay on the optional local SD.
#include <nds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "effects.h"
#include "save.h"
#include "village.h"

typedef struct { const s16 *pcm; unsigned size,rate; } Sample;
static Sample clips[FX_COUNT];
static s16 impact[1200] __attribute__((aligned(32)));
static u8 bank[88*1024] __attribute__((aligned(32)));
static int last[FX_COUNT],lastTime;
unsigned effectsLoaded,soundsPlayed;

static bool readEffects(FILE *f) {
    char magic[4];
    if (fread(magic,1,4,f)!=4 || memcmp(magic,"RVFX",4)) return false;
    size_t pos=0;
    for (int i=0;i<FX_COUNT;i++) {
        u32 header[2];
        if (fread(header,1,8,f)!=8) return false;
        unsigned rate=header[0],length=header[1];
        if ((rate!=16000 && rate!=22050) || !length || (length&3) || length>sizeof bank-pos) return false;
        if (fread(bank+pos,1,length,f)!=length) return false;
        clips[i]=(Sample){(const s16 *)(bank+pos),length,rate};
        pos+=length;
    }
    DC_FlushRange(bank,pos);
    return true;
}

enum { VOCALS=21 };
static struct { const s8 *pcm; unsigned size,rate; } voices[VOCALS];
unsigned voicesLoaded,voiceCount,lastVoice;
static int voiceChannel=-1;

static bool loadVoices(FILE *f) {
    if (fseek(f,0,SEEK_END)) return false;
    long size=ftell(f);
    if (size<4 || size>184*1024 || fseek(f,0,SEEK_SET)) return false;
    u8 *ptr=malloc(size);
    if (!ptr) return false;
    if (fread(ptr,1,size,f)!=(size_t)size || memcmp(ptr,"VOX1",4)) goto bad;
    unsigned pos=4;
    for (int i=0;i<VOCALS;i++) {
        if (pos+8>(unsigned)size) goto bad;
        unsigned rate=*(u32 *)(ptr+pos),len=*(u32 *)(ptr+pos+4);
        pos+=8;
        if ((rate!=8000 && rate!=11025) || !len || (len&3) || len>(unsigned)size-pos) goto bad;
        voices[i].pcm=(const s8 *)ptr+pos;
        voices[i].size=len;
        voices[i].rate=rate;
        pos+=len;
    }
    if (pos!=(unsigned)size) goto bad;
    DC_FlushRange(ptr,size);
    return true;
bad:
    free(ptr);
    return false;
}

void acknowledge(int action) {
    if (!voicesLoaded || !village || game.state!=PLAY || (duel && guestView!=localGuest)) return;
    int role=-1;
    for (int i=0;i<population;i++) if (units[i].selected && !units[i].red) {
        if (role<0 || !units[i].role) role=units[i].role;
        if (!role || action==ATTACK_UNIT) break;
    }
    if (role<0) return;
    static const int answer[]={13,17,18,16,19,12};
    static const int civilian[]={0,9,10,11,12,13,9,14};
    unsigned id=civilian[action];
    if (action==PICK_UNIT) {
        if (role==CAVALRY || role==HEAVY) id=7+voiceCount%2;
        else id=role?5+voiceCount%2:voiceCount%5;
    } else if (role && (action==WALK_UNIT || action==ATTACK_UNIT)) {
        id=(role==CAVALRY || role==HEAVY || role==SCOUT)?20:answer[voiceCount%6];
    }
    if (voiceChannel>=0) soundKill(voiceChannel);
    voiceChannel=soundPlaySample(voices[id].pcm,SoundFormat_8Bit,voices[id].size,
                                 voices[id].rate,117,64,false,0);
    voiceCount++; lastVoice=id+1;
}

void initEffects(void) {
    soundEnable();
    // A soft procedural impact for the autonomous build.
    unsigned seed=513;
    int prev=0;
    for (int i=0;i<1200;i++) {
        seed=1664525u*seed+1013904223u;
        int n=(int)(seed>>16)-32768;
        prev=(prev*3+n)/4;
        impact[i]=(s16)(prev*(1200-i)/1500);
    }
    DC_FlushRange(impact,sizeof impact);
    FILE *f=canSave?fopen("fat:/RIVESFX.BIN","rb"):NULL;
    if (f) { effectsLoaded=readEffects(f); fclose(f); }
    f=canSave?fopen("fat:/RIVESVOX.BIN","rb"):NULL;
    if (f) { voicesLoaded=loadVoices(f); fclose(f); }
    for (int i=0;i<FX_COUNT;i++) {
        if (!effectsLoaded) clips[i]=(Sample){impact,sizeof impact,11025+1500*i};
        last[i]=-90;
    }
}

void playEffect(int id,int x,int y) {
    if (!village || game.state!=PLAY || x<cameraX-20 || x>cameraX+276 ||
        y<cameraY-20 || y>cameraY+212) return;
    if (game.time<lastTime) for (int i=0;i<FX_COUNT;i++) last[i]=-90;
    lastTime=game.time;
    int delay=id==PICK_FRUIT?28:id==SWORD?6:9;
    if (game.time-last[id]<delay) return;
    last[id]=game.time;
    const Sample *s=clips+id;
    int volume=id==PICK_FRUIT?38:id==HAMMER?48:64;
    int pan=clamp(64+(x-cameraX-128)/3,16,112);
    soundPlaySample(s->pcm,SoundFormat_16Bit,s->size,s->rate,volume,pan,false,0);
    soundsPlayed++;
}
