// Stream the optional, locally converted opening before the map is loaded.
// Its ring buffers borrow the terrain array, never the active game heap.
#include "cinema.h"
#include "art.h"
#include <stdio.h>
#include <string.h>

enum { CHUNK=25600, PCM=1024, SLOTS=16, AHEAD=9, FRAMES=2752 };
_Static_assert(SLOTS*(CHUNK+PCM)<=sizeof ground,"Movie workspace exceeds map");
static u8 *const ring=(u8 *)ground;

static bool fetch(FILE *f,unsigned index) {
    u8 *slot=ring+PCM*SLOTS+(index%SLOTS)*CHUNK;
    u8 *sound=ring+(index%SLOTS)*PCM;
    if (fread(slot,1,CHUNK,f)!=CHUNK) return false;
    memcpy(sound,slot+CHUNK-PCM,PCM);
    DC_FlushRange(sound,PCM);
    return true;
}

static inline u16 mix(unsigned a,unsigned b) {
    // Separate colour lanes to avoid carrying into the next component.
    unsigned r=(2*(a&31)+(b&31)+1)/3;
    unsigned g=(2*((a>>5)&31)+((b>>5)&31)+1)/3;
    unsigned z=(2*((a>>10)&31)+((b>>10)&31)+1)/3;
    return 0x8000|r|(g<<5)|(z<<10);
}

static void decode(unsigned index,u16 *dst) {
    const u32 *p=(const u32 *)(ring+PCM*SLOTS+(index%SLOTS)*CHUNK);
    for (int y=0;y<192;y+=4) for (int x=0;x<256;x+=4) {
        u32 colors=*p++,bits=*p++;
        unsigned a=colors&65535,b=colors>>16;
        u16 c[4]={a,mix(a,b),mix(b,a),b};
        u16 *row=dst+y*256+x;
        for (int k=0;k<4;k++,row+=256) {
            row[0]=c[bits&3]; row[1]=c[(bits>>2)&3];
            row[2]=c[(bits>>4)&3]; row[3]=c[(bits>>6)&3];
            bits>>=8;
        }
    }
}

static bool skip(void) {
    scanKeys();
    return keysHeld()&(KEY_A|KEY_B|KEY_START|KEY_TOUCH);
}

void cinema(u16 *stage,u16 *screen,volatile u32 *blanks,void (*caption)(unsigned)) {
    FILE *f=fopen("fat:/RIVESFMV.BIN","rb");
    if (!f) return;
    u32 header[128];
    int channel=-1;
    if (fread(header,1,512,f)!=512 || memcmp(header,"RVF1",4) ||
        header[1]!=FRAMES || header[2]!=CHUNK || header[3]!=PCM ||
        fseek(f,0,SEEK_END) || ftell(f)!=512+FRAMES*CHUNK || fseek(f,512,SEEK_SET)) goto done;
    soundEnable();
    caption(0);
    for (unsigned i=0;i<AHEAD;i++) if (skip() || !fetch(f,i)) goto done;
    unsigned start=0;
    for (unsigned i=0;i<FRAMES;i++) {
        decode(i,stage);
        if (skip()) goto done;
        do {
            swiWaitForVBlank();
            if (skip()) goto done;
        } while (i && *blanks-start<i*4);
        if (!i) {
            start=*blanks;
            channel=soundPlaySample(ring,SoundFormat_8Bit,PCM*SLOTS,15317,118,64,true,0);
        }
        dmaCopy(stage,screen,256*192*2);
        caption(i+1);
        if (i+AHEAD<FRAMES && !fetch(f,i+AHEAD)) goto done;
        // A slow card may miss a frame. Drop pictures until caught up,
        // keeping all audio samples in order.
        while (i+1<FRAMES && *blanks-start>=(i+2)*4) {
            i++;
            if (i+AHEAD<FRAMES && !fetch(f,i+AHEAD)) goto done;
        }
    }
    while (*blanks-start<FRAMES*4 && !skip()) swiWaitForVBlank();
done:
    if (channel>=0) soundKill(channel);
    fclose(f);
    // Never pass the skip tap or key through to a menu item.
    while (skip()) swiWaitForVBlank();
}
