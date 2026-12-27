#include "maps.h"
// Optional read-only graphics from the user's microSD. No writes or asset data in the ROM.
#include "art.h"
#include "save.h"
#include <fat.h>
#include "world_bin.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { REST, WALK, TO_SITE, TO_FOOD, TO_WOOD, TO_MINE, MAKE, PICK, CUT, DIG,
       WITH_WOOD, WITH_GOLD, WITH_STONE, CLUB_IDLE, CLUB_WALK, CLUB_HIT,
       AXE_IDLE, AXE_WALK, AXE_HIT, BOW_IDLE, BOW_WALK, BOW_HIT, PUNCH, SOW,
       MOUNTED, CLIPS=MOUNTED+3*(ROLES-SCOUT) };
typedef struct { u16 first, frames, millis, reserved; } Clip;
typedef struct {
    char magic[4];
    u32 frames;
    Clip clips[CLIPS];
    u16 palette[16];
    u16 sites[KINDS-1+5][64*48];
    u8 tiles[][512];
} Pack;
_Static_assert(sizeof(Pack)==135520, "Unexpected pack layout");
static Pack *art;
u16 ground[GROUND_WORDS] __attribute__((aligned(32)));
static u16 *workers[COUNT];
static unsigned displayed[COUNT], action[COUNT], ticks[COUNT];

static bool readTerrain(FILE *file) {
    u16 palette[256];
    u8 lines[FIXED_WIDTH*4];
    if (fread(palette,1,512,file)!=512) return false;
    for (unsigned offset=0;offset<GROUND_WORDS;offset+=sizeof lines) {
        if (fread(lines,1,sizeof lines,file)!=sizeof lines) return false;
        for (unsigned i=0;i<sizeof lines;i++) ground[offset+i]=palette[lines[i]];
    }
    return true;
}

static Pack *readPack(FILE *file) {
    if (fseek(file,0,SEEK_END)) return NULL;
    long size=ftell(file)-(GROUND_WORDS+512);
    if (size<(long)sizeof(Pack) || size>1700*1024 || fseek(file,0,SEEK_SET)) return NULL;
    Pack *p=malloc(size);
    if (!p) return NULL;
    if (fread(p,1,size,file)!=(size_t)size || memcmp(p->magic,"RVG3",4) ||
        p->frames>3100 || sizeof(Pack)+512*p->frames!=(size_t)size) goto bad;
    for (int i=0;i<CLIPS;i++) {
        const Clip *c=&p->clips[i];
        if (!c->frames || !c->millis || c->first+5u*c->frames>p->frames) goto bad;
    }
    if (!readTerrain(file)) goto bad;
    return p;
bad:
    free(p);
    return NULL;
}

static void tryLocal(void) {
    if (!canSave) return;
    FILE *file=fopen("fat:/RIVES3.BIN","rb");
    if (!file) return;
    art=readPack(file);
    fclose(file);
    if (!art) return;
    DC_FlushRange(art->tiles,art->frames*512);
    for (int i=0;i<COUNT;i++) {
        workers[i]=oamAllocateGfx(&oamMain,SpriteSize_32x32,SpriteColorFormat_16Color);
        if (!workers[i]) goto fail;
    }
    for (int i=0;i<16;i++) {
        SPRITE_PALETTE[32+i]=art->palette[i];
        SPRITE_PALETTE[48+i]=art->palette[i];
    }
    SPRITE_PALETTE[57]=ARGB16(1,11,1,0);
    SPRITE_PALETTE[58]=ARGB16(1,21,2,2);
    SPRITE_PALETTE[59]=ARGB16(1,31,5,4);
    SPRITE_PALETTE[60]=ARGB16(1,31,15,12);
    SPRITE_PALETTE[63]=ARGB16(1,31,6,3);
    return;
fail:
    free(art);
    art=NULL;
}

static struct {
    char magic[4];
    u16 color[TERRAIN_COUNT][8][200];
    u16 trees[4][64*48];
    u16 animals[55][400];
} tiles;
static bool converted;

const u16 *grove(const Place *site) {
    if (!atlas.type || !converted) return NULL;
    if (site->kind==BERRIES) return tiles.trees[3];
    if (site->kind!=TREE) return NULL;
    int group=site->y<HEIGHT/3?2:site->y>HEIGHT*2/3?0:1;
    return tiles.trees[group];
}

bool drawWildlife(u16 *to,const Place *q,int x,int y) {
    if (!converted) return false;
    int side=(q->x/10+q->y/5)%5;
    bool flip=((q->x/10)&1)!=0;
    int frame=side*6+((game.time/12+q->x)%6);
    if (q->hp==1) frame=50+side;
    else if (q->timer) {
        int p=q->timer/32-1;
        flip=mapX(p)>q->x;
        side=mapY(p)<q->y?3:1;
        frame=30+side*4+(game.time/4)%4;
    }
    const u16 *pic=tiles.animals[frame];
    for (int j=0;j<20;j++) for (int k=0;k<20;k++) {
        int u=x+k-10,v=y+j-15;
        if ((unsigned)u>=256 || (unsigned)v>=192) continue;
        u16 c=pic[j*20+(flip?19-k:k)];
        if (c) to[v*256+u]=c;
    }
    return true;
}

static int heightAt(int p) {
    static const int height[]={220,154,0,103,72};
    return height[biome[p]];
}

static int corner(int p,int a,int b) {
    if (p%N==0 || p%N==N-1 || p<N || p>=CELLS-N) return heightAt(p);
    return (heightAt(p)+heightAt(p+a)+heightAt(p+b)+heightAt(p+a+b))/4;
}

void refreshTerrain(bool randomMap) {
    bool loaded=false;
    if (randomMap) {
        converted=false;
        FILE *f=art?fopen("fat:/RIVESMAP.BIN","rb"):NULL;
        if (f) {
            converted=fread(&tiles,1,sizeof tiles,f)==sizeof tiles && !memcmp(tiles.magic,"MAP2",4);
            fclose(f);
        }
        const u16 fallback[TERRAIN_COUNT]={ARGB16(1,13,19,6),ARGB16(1,23,17,8),
            ARGB16(1,5,12,18),ARGB16(1,28,23,14),ARGB16(1,16,19,14)};
        for (int i=0;i<DIAMOND_WORDS;i++) ground[i]=ARGB16(1,0,0,0);
        unsigned rng=atlas.seed;
        for (int p=0;p<CELLS;p++) {
            int x=mapX(p),y=mapY(p),kind=biome[p];
            rng=rng*1664525u+1013904223u;
            unsigned variant=rng>>29;
            // Blend from the tile centre to shared vertices to avoid a sawtooth shore.
            int west=corner(p,-1,N),east=corner(p,1,-N);
            int north=corner(p,-1,-N),south=corner(p,1,N);
            int height=heightAt(p);
            bool boundary=west!=height || east!=height || north!=height || south!=height;
            for (int j=0;j<10;j++) {
                int half=1+2*(j<5?j:9-j);
                u16 *dst=ground+diamondIndex(x-10,y+j-5);
                for (int k=10-half;k<10+half;k++) {
                    int texture=kind;
                    rng=rng*1664525u+1013904223u;
                    if (boundary) {
                        int h=20*height+abs(2*k-19)*((k<10?west:east)-height)
                            +2*abs(2*j-9)*((j<5?north:south)-height);
                        h+=(int)(rng>>24)-128;
                        texture=h<850?SEA:h<1320?FORD:h<2500?BEACH:h<3690?EARTH:GRASS;
                    }
                    if (converted) dst[k]=tiles.color[texture][variant][20*j+k];
                    else dst[k]=fallback[texture]+((rng>>30)*33);
                }
            }
        }
        loaded=true;
    } else if (art) {
        FILE *f=fopen("fat:/RIVES3.BIN","rb");
        if (f) {
            if (!fseek(f,sizeof *art+art->frames*512,SEEK_SET)) loaded=readTerrain(f);
            fclose(f);
        }
    }
    if (!loaded) {
        const u16 *pal=(const u16 *)world_bin;
        unsigned n=0;
        for (unsigned i=512;i+1<world_bin_size;i+=2)
            for (int k=0;k<world_bin[i] && n<GROUND_WORDS;k++) ground[n++]=pal[world_bin[i+1]];
    }
    DC_FlushRange(ground,sizeof ground);
}

void loadArt(void) {
    tryLocal();
    if (!art) refreshTerrain(false);
    else DC_FlushRange(ground,sizeof ground);
}

bool hasArt(void) { return art!=NULL; }
const u16 *siteArt(int kind) { return art->sites[kind==GAZELLE?BERRIES:kind>GAZELLE?kind-1:kind]; }

static unsigned activity(const Unit *u,const Job *j) {
    if (!village || u->role) {
        unsigned base=u->role>=SCOUT ? MOUNTED+3*(u->role-SCOUT) : u->role==BOW ? BOW_IDLE :
            (village && !u->red && game.axemen) ? AXE_IDLE : CLUB_IDLE;
        return base+(u->strike?2:(u->left || u->pending));
    }
    if (u->strike) return j->task==HARVEST && place[j->site].kind==GAZELLE?BOW_HIT:PUNCH;
    if (u->left || u->pending) {
        if (j->carry) {
            if (j->kind==TREE) return WITH_WOOD;
            if (j->kind==GOLDMINE) return WITH_GOLD;
            if (j->kind==QUARRY) return WITH_STONE;
            return TO_FOOD;
        }
        if (j->task==BUILD || j->task==REPAIR) return TO_SITE;
        if (j->task!=HARVEST) return WALK;
        return j->kind==BERRIES ? TO_FOOD : j->kind==TREE ? TO_WOOD : TO_MINE;
    }
    if (j->task==BUILD || j->task==REPAIR) return MAKE;
    if (j->task!=HARVEST) return REST;
    if (place[j->site].kind==FARM) return SOW;
    return j->kind==BERRIES ? PICK : j->kind==TREE ? CUT : DIG;
}

// The CD stores south, south-west, west, north-west and north.
// Mirroring around the point between the feet yields the other three views.
static int heading(int x,int y) {
    int a=abs(x), b=abs(y)*2;
    if (a*2<b || !a) return y<0 ? 4 : 0;
    int side=b*2<a ? 2 : y<0 ? 3 : 1;
    return x>0 ? -side : side;
}

static void dot(u16 *gfx,int x,int y,int c) {
    int index=(y/8*4+x/8)*16+(y%8)*2+(x%8)/4;
    int shift=(x&3)*4;
    gfx[index]=(gfx[index]&~(15<<shift))|(c<<shift);
}

static void mark(u16 *gfx,const Unit *u,bool showBar) {
    if (u->selected) for (int y=0;y<8;y++) for (int x=0;x<16;x++) {
        int a=2*x-15,b=2*y-7,d=a*a+5*b*b;
        if (d>=150 && d<=250 && (y>4 || x<4 || x>11)) dot(gfx,x+8,y+18,15);
    }
    if (showBar) {
        int filled=clamp(12*u->hp/maxHp(u),0,12);
        for (int x=0;x<12;x++) {
            int dx=u->heading<0?21-x:10+x;
            dot(gfx,dx,1,1);
            dot(gfx,dx,2,x<filled?15:1);
        }
    }
}

unsigned drawWorkers(void) {
    unsigned visible=0;
    // Sprites with the same frame and markings can share one VRAM slot.
    // Only earlier entries drawn in this pass may be reused.
    u8 cache[256]={0};
    for (int i=0;i<population;i++) {
        Unit *u=&units[i];
        Job *j=&job[i];
        int x=u->x-cameraX,y=u->y-cameraY;
        bool hide=(village && (game.state!=PLAY || menu)) || x<=-16 || x>=272 || y<=-10 || y>=214;
        if (village && u->red && visibility(u->x,u->y)<2) hide=true;
        visible+=!hide;
        unsigned anim=activity(u,j);
        if (u->strike) u->heading=heading(u->aimX-u->x,u->aimY-u->y);
        else if (u->left) {
            int next=u->path[u->left-1];
            u->heading=heading(mapX(next)-mapX(u->at),mapY(next)-mapY(u->at));
        } else if ((anim>=MAKE && anim<=DIG) || anim==SOW) {
            Place *q=&place[j->site];
            u->heading=heading(q->x-u->x,q->y-u->y);
        }
        if (action[i]!=anim) { ticks[i]=0; action[i]=anim; }
        Clip *c=&art->clips[anim];
        unsigned phase=ticks[i]*1000/(30*c->millis);
        if (!village || game.state==PLAY) ticks[i]=(ticks[i]+1)%600000;
        bool still=anim==REST || anim==CLUB_IDLE || anim==AXE_IDLE || anim==BOW_IDLE ||
                   (anim>=MOUNTED && (anim-MOUNTED)%3==0);
        unsigned id=c->first+abs(u->heading)*c->frames+(phase+(still?i:0))%c->frames;
        bool bar=village && (u->selected || u->red || u->hit || u->hp<maxHp(u));
        unsigned key=id+1+(u->selected<<12)+(bar?((unsigned)u->hp<<14)+(u->heading<0?8192:0):0);
        int slot=i;
        if (!hide) {
            unsigned h=(key*2654435761u)>>24;
            int other=cache[h]-1;
            if (other>=0 && displayed[other]==key) slot=other;
            else {
                if (displayed[i]!=key) {
                    dmaCopy(art->tiles[id],workers[i],512);
                    if (bar || u->selected) mark(workers[i],u,bar);
                    displayed[i]=key;
                }
                cache[h]=i+1;
            }
        }
        oamSet(&oamMain,i,x-16,y-22,0,u->red?3:2,SpriteSize_32x32,SpriteColorFormat_16Color,
               workers[slot],-1,false,hide,u->heading<0,false,false);
    }
    return visible;
}
