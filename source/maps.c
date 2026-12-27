// Original small-map generator. The random stream only depends on the map
// settings, never on an animation, a clock tick, or the current camera.
#include "maps.h"
#include "village.h"
#include <stdlib.h>
#include <string.h>

Atlas atlas;
uint8_t biome[CELLS],sight[VCOL*VROW];
unsigned knownArea,mapRevision;
static unsigned sequence;
static uint8_t live[VCOL*VROW];
static int randomBelow(int n) {
    sequence=1664525u*sequence+1013904223u;
    return (sequence>>8)%(unsigned)n;
}

void fixedWorld(void) {
    if (atlas.type) mapRevision++;
    memset(&atlas,0,sizeof atlas);
    knownArea=0;
}

static void reveal(int x,int y,int radius) {
    x/=8; y/=8;
    for (int j=-radius/2;j<=radius/2;j++) {
        if ((unsigned)(y+j)>=VROW) continue;
        int span=radius-abs(j);
        while (span*span+4*j*j>radius*radius) span--;
        int from=clamp(x-span,0,VCOL-1),to=clamp(x+span,0,VCOL-1);
        memset(live+(y+j)*VCOL+from,1,to-from+1);
    }
}

void updateSight(void) {
    if (!atlas.type || atlas.visible) return;
    memset(live,0,sizeof live);
    for (int i=0;i<population;i++) if (!units[i].red)
        reveal(units[i].x,units[i].y,units[i].role==SCOUT?19:11);
    for (int p=0;p<places;p++) {
        Place *q=place+p;
        if (q->hp && !q->red && !q->work && !goods(q))
            reveal(q->x,q->y,q->kind==TOWER?19:q->kind==FORUM?15:9);
    }
    if (!knownArea || memcmp(live,sight,sizeof live)) {
        memcpy(sight,live,sizeof live);
        knownArea=0;
        for (int k=0;k<VCOL*VROW;k++) {
            atlas.explored[k]|=live[k];
            knownArea+=atlas.explored[k];
        }
        landDirty=true;
    }
}

static int rangeTo(int x,int y,int a,int b) {
    return abs(a-x)+2*abs(b-y);
}

static void generate(int hx,int hy) {
    enum { SLICES=10, STEP=HEIGHT/SLICES, POOLS=7 };
    int index=0,river[SLICES+1],px[POOLS],py[POOLS],sz[POOLS];
    int ford=HEIGHT/2-55+randomBelow(12)*10;
    for (int k=0;k<=SLICES;k++) river[k]=WIDTH/2-32+randomBelow(65);
    for (int k=0;k<POOLS;k++) {
        px[k]=340+randomBelow(WIDTH-680);
        py[k]=85+randomBelow(HEIGHT-170);
        sz[k]=50+randomBelow(48);
    }
    for (int i=0;i<CELLS;i++) {
        int x=mapX(i),y=mapY(i),f=y/STEP,r=y%STEP;
        int middle=(river[f]*(STEP-r)+river[f+1]*r)/STEP;
        int d=abs(x-middle);
        int value=GRASS;
        if (atlas.type==RIVERS) {
            if (d<26) value=abs(y-ford)<15 || abs(y-150)<12 || abs(y-(HEIGHT-150))<12?FORD:SEA;
            else if (d<40) value=BEACH;
        }
        if (atlas.type==LAKES) for (int k=0;k<POOLS;k++) {
            int dx=x-px[k],dy=2*(y-py[k]),dist=dx*dx+dy*dy;
            if (dist<sz[k]*sz[k] && abs(y-HEIGHT/2)>12) { value=SEA; break; }
            if (dist<(sz[k]+17)*(sz[k]+17)) value=BEACH;
        }
        if (atlas.type==LAND && (i%N<4 || i%N>=N-4 || i/N<4 || i/N>=N-4)) {
            int border=clamp(2+river[f]%3,2,4);
            value=(i%N<border || i%N>=N-border || i/N<border || i/N>=N-border)?SEA:BEACH;
        }
        int near=rangeTo(x,y,hx,hy);
        int far=rangeTo(x,y,WIDTH-hx,HEIGHT-hy);
        if (near<108 || far<108) value=GRASS;
        if (value==GRASS && (near<60 || far<60 ||
            (abs((x/50)%7-3)*20+abs(y-(river[f]-HEIGHT/2))*2<65))) value=EARTH;
        biome[i]=value;
        if (x==hx && y==hy) index=i;
    }
    // Prove all dry tiles are connected. Remove isolated peninsulas.
    static uint16_t queue[CELLS];
    // Sight is empty until the two camps have been created. Reuse its
    // scratch space to avoid a whole 4 KiB grid on the ARM9 stack.
    _Static_assert(sizeof live>=CELLS,"sight scratch too small");
    uint8_t *seen=live;
    memset(seen,0,CELLS);
    int tail=1;
    seen[index]=1; queue[0]=index;
    for (int j=0;j<tail;j++) {
        int i=queue[j],nb[]={i-1,i+1,i-N,i+N};
        for (int k=0;k<4;k++) {
            int p=nb[k];
            if (p<0 || p>=CELLS || abs(p%N-i%N)>1 || seen[p] || biome[p]==SEA) continue;
            seen[p]=1; queue[tail++]=p;
        }
    }
    if (!seen[CELLS-1-index]) {
        for (int i=0;i<CELLS;i++) if (biome[i]==SEA) biome[i]=GRASS;
    } else for (int i=0;i<CELLS;i++) if (!seen[i]) biome[i]=SEA;
}

static bool scatter(int k,int cx,int cy,int min,int max,int gap) {
    int offset=randomBelow(CELLS);
    for (int a=0;a<CELLS;a++) {
        int p=(offset+a*97)%CELLS;
        if (biome[p]==SEA || biome[p]==FORD) continue;
        int x=mapX(p),y=mapY(p);
        if (x>WIDTH/2-60 || x<125 || y<70 || y>HEIGHT-70) continue;
        // Leave the workers and the doorway clear on both starting screens.
        if (abs(x-place[0].x)<52 && abs(y-place[0].y)<43) continue;
        int d=rangeTo(x,y,cx,cy);
        if (d<min || d>max || rangeTo(x,y,place[0].x,place[0].y)<56) continue;
        int mirror=CELLS-1-p;
        if (biome[mirror]==SEA || biome[mirror]==FORD) continue;
        bool close=false;
        for (int i=1;i<places;i++) {
            if (i==RED_FORUM) continue;
            if (rangeTo(x,y,place[i].x,place[i].y)<(place[i].kind==k?gap:48)) {
                close=true;break;
            }
        }
        if (close) continue;
        int quantity=k==GOLDMINE || k==QUARRY?250:150;
        // First four sites have fixed positions in the original save format.
        if (k<=QUARRY && place[k].kind==k && !place[k].hp) {
            place[k]=(Place){.kind=k,.x=x,.y=y,.hp=1,.left=quantity};
        } else addPlace(k,x,y,quantity,0);
        addPlace(k,WIDTH-x,HEIGHT-y,quantity,0);
        return true;
    }
    return false;
}

static void resources(int hx,int hy) {
    for (int k=BERRIES;k<=QUARRY;k++) scatter(k,hx,hy,60,k<=TREE?100:156,36);
    for (int k=0;k<3;k++) scatter(BERRIES,place[1].x,place[1].y,20,60,20);
    for (int k=0;k<6;k++) scatter(TREE,place[2].x,place[2].y,20,90,20);
    int first=places;
    if (scatter(TREE,hx,hy,155,250,42))
        for (int k=0;k<5;k++) scatter(TREE,place[first].x,place[first].y,20,75,20);
    for (int k=0;k<3;k++) scatter(GOLDMINE,hx,hy,125,280,30);
    scatter(QUARRY,hx,hy,120,260,32);
    scatter(BERRIES,hx,hy,140,220,35);
    // If a shore or the arrival clearing clips a grove, redistribute its
    // missing deposits in dry country farther from the home forum.
    static const int goals[]={0,5,13,4,2,3};
    for (int j=0;j<=4;j++) {
        int kind=j==4?GAZELLE:BERRIES+j,missing=goals[j+1];
        for (int p=1;p<places;p++) if (place[p].kind==kind && place[p].hp && place[p].x<WIDTH/2) missing--;
        for (int k=0;k<missing;k++) {
            if (kind==GAZELLE && scatter(kind,hx,hy,85,126,35)) continue;
            scatter(kind,hx,hy,65,345,20);
        }
    }
}

void newWorld(unsigned type,unsigned seed,bool visible) {
    startVillage(true);
    mapRevision++;
    atlas.seed=seed; atlas.type=type; atlas.visible=visible;
    sequence=(seed+1)*2654435761u+type;
    int hx=340+randomBelow(5)*20,hy=245+randomBelow(16)*10;
    generate(hx,hy);
    population=0; places=6;
    villageGrid(false); villageGrid(true);
    memset(place,0,sizeof place);
    for (int k=BERRIES;k<=QUARRY;k++) place[k].kind=k;
    place[0]=(Place){.kind=FORUM,.x=hx,.y=hy,.hp=600};
    place[RED_FORUM]=(Place){.kind=FORUM,.x=WIDTH-hx,.y=HEIGHT-hy,.hp=600,.red=true};
    setObstacle(hx,hy,true); setObstacle(WIDTH-hx,HEIGHT-hy,true);
    resources(hx,hy);
    for (int i=-1;i<=1;i++) spawn(hx+20*i,hy+20,VILLAGER,false);
    setupCombat();
    for (int i=-1;i<=1;i++) spawn(WIDTH-hx+20*i,HEIGHT-hy+20,VILLAGER,true);
    realm.conquest=1;
    memcpy(realm.redStock,stock,sizeof stock);
    game.raid=7200;
    cameraTo(hx,hy);
    updateSight();
    landDirty=true;
}
