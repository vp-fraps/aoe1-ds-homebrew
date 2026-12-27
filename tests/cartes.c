// Host validation of the DS row layout, map generation and camera bounds.
#include "terrain.h"
#include "maps.h"
#include "village.h"
#include "effects.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

unsigned char walls_bin[CELLS];
void acknowledge(int action) { (void)action; }
void playEffect(int id,int x,int y) { (void)id; (void)x; (void)y; }

static void checkRows(void) {
    static unsigned char written[GROUND_WORDS];
    int total=0;
    for (int y=0;y<HEIGHT;y++) {
        Row r=diamondRow(y);
        assert(r.start==total && r.start>=0);
        int span=WIDTH-2*r.edge;
        assert(span>0);
        total+=span;
        for (int x=0;x<=WIDTH-256;x++) {
            int a=clamp(r.edge-x,0,256),b=clamp(WIDTH-r.edge-x,0,256);
            assert(a<=b);
            if (a<b) {
                assert(diamondIndex(x+a,y)>=r.start);
                assert(diamondIndex(x+b,y)<=total);
            }
        }
    }
    assert(total==DIAMOND_WORDS && total<=GROUND_WORDS);
    int pixels=0;
    for (int p=0;p<CELLS;p++) for (int j=0;j<10;j++) {
        int y=mapY(p)+j-5,x=mapX(p)-10;
        Row r=diamondRow(y);
        assert(y>=0 && y<HEIGHT && x>=r.edge && x+20<=WIDTH-r.edge);
        int half=1+2*(j<5?j:9-j);
        for (int k=10-half;k<10+half;k++) {
            int slot=diamondIndex(x+k,y);
            assert(slot>=0 && slot<total && !written[slot]);
            written[slot]=1;
            pixels++;
        }
    }
    assert(pixels==CELLS*100);
    for (int y=0;y<64;y++) for (int x=0;x<128;x++) {
        if (abs(x-64)+2*abs(y-32)>63) continue;
        for (int j=0;j<7;j+=2) {
            Row r=diamondRow(y*10+1+j);
            assert(x*10+1>=r.edge && x*10+7<WIDTH-r.edge);
            assert(x*15/2+6<FIXED_WIDTH && y*15/2+j<FIXED_HEIGHT);
        }
    }
    printf("%d unique pixels in %d bytes, %d possible scanline copies\n",
           pixels,total*2,HEIGHT*(WIDTH-255));
}

static void checkCamera(bool wide) {
    int a=wide?0:ORIGIN_X,b=wide?0:ORIGIN_Y;
    for (int p=0;p<CELLS;p++) {
        if (!wide && (p%N<8 || p%N>=N-8 || p/N<8 || p/N>=N-8)) continue;
        int x=mapX(p),y=mapY(p);
        cameraTo(x,y);
        assert(cameraX>=a && cameraY>=b);
        assert(cameraX+256<=WIDTH-a && cameraY+192<=HEIGHT-b);
        assert(x>=cameraX && x<cameraX+256 && y>=cameraY && y<cameraY+192);
    }
}

static void checkMaps(void) {
    for (int type=LAND;type<=LAKES;type++) {
        unsigned longest=0;
        for (int seed=1;seed<10000;seed++) {
            newWorld(type,seed,false);
            if (seed==1) checkCamera(true);
            assert(place[0].x+place[RED_FORUM].x==WIDTH);
            assert(place[0].y+place[RED_FORUM].y==HEIGHT);
            assert(!memcmp(stock,realm.redStock,sizeof stock));
            int stocks[2][4]={{0}};
            for (int p=1;p<places;p++) {
                Place *q=place+p;
                if (q->kind<BERRIES || q->kind>QUARRY) continue;
                assert(q->hp && q->left);
                stocks[q->x>WIDTH/2][q->kind-BERRIES]+=q->left;
            }
            assert(!memcmp(stocks[0],stocks[1],sizeof stocks[0]));
            assert(stocks[0][3]>=500);
            // Validate paths from workers near the base to the opposite camp.
            int from=units[0].at;
            int to=nearestTile(place[RED_FORUM].x,place[RED_FORUM].y,-1);
            int steps=walkDistance(from,to,ROUTE);
            assert(steps>0 && steps<=ROUTE);
            if ((unsigned)steps>longest) longest=steps;
            if (seed%79==0) {
                routeUnit(0,to);
                for (int t=0;t<STEPS*steps+8;t++) simulate();
                assert(units[0].at==to && !pathErrors);
            }
        }
        printf("terrain %d: 9999 seeds, longest start-to-base route %u steps\n",type,longest);
    }
}

static void checkDetour(void) {
    // A continuous serpentine trail longer than the per-unit path buffer.
    resetWorld();
    atlas.type=LAKES;
    memset(biome,SEA,sizeof biome);
    for (int y=0;y<N;y+=2) {
        memset(biome+y*N,GRASS,N);
        biome[(y+1)*N+((y&2)?0:N-1)]=GRASS;
    }
    villageGrid(false);
    villageGrid(true);
    population=1;
    units[0]=(Unit){.x=mapX(0),.y=mapY(0),.role=VILLAGER};
    int last=(N-1)*N;
    int steps=walkDistance(0,last,CELLS);
    assert(steps>ROUTE && steps<CELLS);
    routeUnit(0,last);
    for (int t=0;t<steps*STEPS && movingCount();t++) simulate();
    assert(units[0].at==last && traversals==(unsigned)steps && !pathErrors);
    printf("%d-step detour completed in %u segments\n",steps,individualPaths);
}

int main(void) {
    checkRows();
    fixedWorld();
    resetWorld();
    checkCamera(false);
    checkMaps();
    checkDetour();
    return 0;
}
