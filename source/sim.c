#include "maps.h"
#include "sim.h"
#include "village.h"
#include "walls_bin.h"
#include <stdlib.h>
#include <string.h>

Unit units[COUNT];
int population;
static unsigned char solid[CELLS];
static const unsigned char *blocked=walls_bin;
static bool settlement;
bool passable(int tile) {
    return (unsigned)tile<CELLS && !blocked[tile];
}
void villageGrid(bool enable) {
    settlement=enable;
    if (!enable) {
        for (int p=0;p<CELLS;p++) solid[p]=atlas.type?biome[p]==SEA:walls_bin[p];
    }
    blocked=enable?solid:walls_bin;
}
int cameraX,cameraY,markerX,markerY,markerTicks,lastGroup;
unsigned pathErrors, orders, traversals;
unsigned fieldsBuilt, sharedPaths, individualPaths;

// One reverse distance field for the most recent group order. An earlier
// order can always finish by using an individual shortest path instead.
static uint16_t cost[CELLS];
static bool useField[COUNT];

// Orthogonal neighbours in map space are diagonal on the two screens.
static uint16_t queue[CELLS],parent[CELLS],seen[CELLS];
static unsigned char reserved[CELLS];
static uint16_t generation;
static int tail, nextPlanner;

static inline void visit(int p,int q) {
    if (passable(q) && seen[q]!=generation) {
        seen[q]=generation;
        parent[q]=p;
        queue[tail++]=q;
    }
}

static void expand(int p) {
    if (p>=N) visit(p,p-N);
    if (p<CELLS-N) visit(p,p+N);
    if (p%N) visit(p,p-1);
    if (p%N!=N-1) visit(p,p+1);
}

static void beginSearch(int root) {
    if (!++generation) { memset(seen,0,sizeof seen); generation=1; }
    queue[0]=root;
    seen[root]=generation;
    tail=1;
}

// Reuse the planner's transient queue. This does not disturb shared paths.
int walkDistance(int start,int end,int limit) {
    if (!passable(start) || !passable(end)) return CELLS;
    beginSearch(start);
    int depth=0,head=0;
    while (head<tail && depth<=limit) {
        if (seen[end]==generation) return depth;
        int next=tail;
        while (head<next) expand(queue[head++]);
        depth++;
    }
    return CELLS;
}

void resetWorld(void) {
    settlement=false;
    blocked=walls_bin;
    fieldsBuilt=sharedPaths=individualPaths=0;
    memset(useField,0,sizeof useField);
    population=COUNT;
    memset(units,0,sizeof units);
    cameraX=ORIGIN_X+352; cameraY=ORIGIN_Y+139; lastGroup=-1;
    orders=pathErrors=traversals=markerTicks=nextPlanner=0;
    for (int i=0;i<COUNT;i++) {
        Unit *u=units+i;
        int d=((i/25)&1 ? 1 : -1)*(3+2*(i%5));
        int sum=N-11+2*((i/5)%5)+(i>=50?12:0);
        u->dest=u->at=(sum+d)/2+N*((sum-d)/2);
        u->x=mapX(u->at); u->y=mapY(u->at);
        u->flip=d>0;
        u->role=1; u->hp=40; u->heading=d>0?1:-1;
    }
}

void moveCamera(int dx,int dy) {
    bool wide=settlement && atlas.type;
    int startX=wide?0:ORIGIN_X,startY=wide?0:ORIGIN_Y;
    cameraY=clamp(cameraY+dy,startY,HEIGHT-192-startY);
    // Keep the viewport centred on the playable diamond.
    int offset=abs(cameraY+96-HEIGHT/2)*2;
    if (offset>92) startX+=offset-92;
    cameraX=clamp(cameraX+dx,startX,WIDTH-256-startX);
}

unsigned movingCount(void) {
    unsigned n=0;
    for (int i=0;i<population;i++) n+=units[i].pending || units[i].left;
    return n;
}
unsigned selectionCount(void) {
    unsigned n=0;
    for (int i=0;i<population;i++) n+=units[i].selected;
    return n;
}

void selectGroup(int group) {
    lastGroup=group;
    for (int i=0;i<population;i++)
        units[i].selected=!units[i].red && (group==4 || i/25==group);
}
void recenter(void) {
    int x=0,y=0,n=0;
    for (int i=0;i<population;i++) if (units[i].selected) {
        x+=units[i].x; y+=units[i].y; n++;
    }
    cameraX=n?x/n-128:ORIGIN_X+352;
    cameraY=n?y/n-96:ORIGIN_Y+139;
    moveCamera(0,0);
}
void selectArea(int x0,int y0,int x1,int y1) {
    if (x1<x0) { int tmp=x0; x0=x1; x1=tmp; }
    if (y1<y0) { int tmp=y0; y0=y1; y1=tmp; }
    lastGroup=-1;
    for (int i=0;i<population;i++) {
        Unit *u=units+i;
        int x=u->x-cameraX,y=u->y-cameraY-6;
        u->selected=!u->red && x0<=x && x<=x1 && y0<=y && y<=y1;
    }
}

void routeUnit(int i,int tile) {
    useField[i]=false;
    Unit *u=units+i;
    u->dest=tile;
    if (u->left && u->step) {
        u->path[0]=u->path[u->left-1];
        u->left=1;
    } else u->left=0;
    u->pending=true;
}

void removeUnit(int i) {
    population--;
    units[i]=units[population];
    dispatch.meat[i]=dispatch.meat[population];
    otherSelected[i]=otherSelected[population];
    useField[i]=useField[population];
    useField[population]=false;
    if (nextPlanner>=population) nextPlanner=0;
}

bool setObstacle(int x,int y,bool block) {
    // All buildings are snapped to this isometric grid at placement time.
    int a=2*(y-5)+x-WIDTH/2,b=2*(y-5)-x+WIDTH/2;
    if (a%20 || b%20 || (unsigned)a>=20*N || (unsigned)b>=20*N) return false;
    int p=a/20+N*(b/20);
    if (atlas.type?biome[p]==SEA:walls_bin[p]) return false;
    if (!block) { solid[p]=false; return true; }
    if (solid[p]) return false;
    for (int i=0;i<population;i++) {
        Unit *u=units+i;
        if (u->at==p || u->dest==p || (u->step && u->left && u->path[u->left-1]==p)) return false;
    }
    // Never close the only exit from a section of the playable map.
    solid[p]=true;
    // Connectivity can only change between the removed cell's neighbours.
    // Stop as soon as we have found them instead of scanning the whole map.
    int adjacent[4]={p-N,p+N,p-1,p+1}, n=0;
    for (int j=0;j<4;j++) {
        int k=adjacent[j];
        if (passable(k) && abs(p%N-k%N)<=1) adjacent[n++]=k;
    }
    if (n>1) {
        beginSearch(adjacent[0]);
        int h=0;
        for (int j=1;j<n;j++) {
            while (h<tail && seen[adjacent[j]]!=generation) expand(queue[h++]);
            if (seen[adjacent[j]]!=generation) { solid[p]=false; return false; }
        }
    }
    memset(useField,0,sizeof useField);
    for (int i=0;i<population;i++) {
        Unit *u=units+i;
        for (unsigned j=0;j<u->left;j++) if (u->path[j]==p) {
            routeUnit(i,u->dest); break;
        }
    }
    return true;
}

// One destination per unit. Reserve the unselected units' final positions.
// Flood outward from the nearest dry tile, not through the river.
void sendTo(int x,int y) {
    if (!selectionCount()) return;
    int target=-1,best=1000000;
    for (int i=0;i<CELLS;i++) if (passable(i)) {
        int d=abs(x-mapX(i))+2*abs(y-mapY(i));
        if (d<best) { target=i; best=d; }
    }
    if (target<0) return;
    orders++;
    markerX=mapX(target); markerY=mapY(target); markerTicks=28;
    memset(reserved,0,sizeof reserved);
    for (int i=0;i<population;i++) if (!units[i].selected) reserved[units[i].dest]=1;
    bool group=selectionCount()>=5;
    if (group) {
        memset(useField,0,sizeof useField);
        // Stagger ranks by a full sprite width.
        int row=(target+target/N)&1;
        for (int i=0;i<CELLS;i++) if (((i+i/N)&1)!=row) reserved[i]=1;
    }
    beginSearch(target);
    int h=0;
    for (int i=0;i<population;i++) if (units[i].selected) {
        while (h<tail && reserved[queue[h]]) { expand(queue[h]); h++; }
        if (h==tail) { pathErrors++; break; }
        routeUnit(i,queue[h++]);
        useField[i]=group;
        expand(units[i].dest);
    }
    if (group) {
        // Reuse the search for formation slots. Parents precede children
        // in this queue, so computing every cell's distance is one pass.
        while (h<tail) expand(queue[h++]);
        cost[target]=0;
        for (int k=1;k<tail;k++) {
            int p=queue[k];
            cost[p]=cost[parent[p]]+1;
        }
        fieldsBuilt++;
    }
}
void tap(int x,int y) {
    int index=-1,best=63;
    for (int i=0;i<population;i++) {
        if (units[i].red) continue;
        int dx=units[i].x-cameraX-x,dy=units[i].y-cameraY-y-6;
        int dist=dx*dx+dy*dy;
        if (dist<best) { best=dist; index=i; }
    }
    if (index>=0) {
        selectGroup(-1);
        units[index].selected=true;
    } else sendTo(cameraX+x,cameraY+y);
}

// Follow the shared field among steps that close the gap to the unit's own
// reserved slot. We accept only a provably shortest route. If an obstacle
// needs a detour, let the original individual search find it.
static bool sharedRoute(Unit *u) {
    int from=u->at, dx=u->dest%N-from%N, dy=u->dest/N-from/N;
    int length=abs(dx)+abs(dy);
    if (length>ROUTE) return false;
    int sx=dx<0?-1:1, sy=dy<0?-N:N;
    dx=abs(dx); dy=abs(dy);
    for (int k=length-1;k>=0;k--) {
        int x=from+sx, y=from+sy;
        bool canX=dx && passable(x), canY=dy && passable(y);
        if (!canX && !canY) return false;
        if (canX && (!canY || cost[x]<cost[y] || (cost[x]==cost[y] && dx>=dy))) {
            from=x; dx--;
        } else {
            from=y; dy--;
        }
        u->path[k]=from;
    }
    u->pending=false;
    u->left=length;
    sharedPaths++;
    return true;
}

static void plan(Unit *u) {
    individualPaths++;
    u->pending=false;
    beginSearch(u->at);
    for (int h=0;h<tail && seen[u->dest]!=generation;h++) expand(queue[h]);
    if (seen[u->dest]==generation) {
        // A winding shore or several buildings may require more than ROUTE
        // steps. Reuse the finished BFS queue for the reverse path and walk
        // its first segment. Keep the final destination for the next search.
        unsigned length=0;
        for (int p=u->dest;p!=u->at;p=parent[p]) queue[length++]=p;
        u->pending=length>ROUTE;
        u->left=u->pending?ROUTE:length;
        memcpy(u->path,queue+(length-u->left),u->left*sizeof *u->path);
        return;
    }
    u->left=0; u->dest=u->at; pathErrors++;
}

void simulate(void) {
    // Limit expensive searches per tick. Round robin also handles rapid changes.
    int budget=3, fast=12;
    for (int k=0;k<population && budget;k++) {
        Unit *u=units+nextPlanner;
        nextPlanner=(nextPlanner+1)%population;
        if (u->pending && !u->left) {
            if (useField[u-units] && sharedRoute(u)) {
                if (!--fast) break;
            } else { plan(u); budget--; }
        }
    }
    // Reserve tiles in transit. Waiting troops can still swap positions,
    // avoiding a permanent lock in a narrow passage.
    memset(reserved,0,sizeof reserved);
    for (int i=0;i<population;i++) {
        Unit *u=units+i;
        if (u->step) reserved[u->path[u->left-1]]=1;
    }
    for (int i=0;i<population;i++) {
        Unit *u=units+i;
        if (!u->left) continue;
        int end=u->path[u->left-1];
        if (!u->step && reserved[end]) continue;
        reserved[end]=1;
        int x=mapX(u->at), y=mapY(u->at);
        u->flip=mapX(end)<x;
        int duration=STEPS;
        if (settlement && u->role>=SCOUT) duration=(u->role==HOPLITE || u->role==PHALANX)?10:5;
        if (settlement && u->role==VILLAGER && (u->red?otherWheel:realm.wheel)==-1) duration=6;
        u->step=clamp(u->step+1,1,duration);
        u->x=x+(mapX(end)-x)*(int)u->step/duration;
        u->y=y+(mapY(end)-y)*(int)u->step/duration;
        if ((int)u->step>=duration) {
            if (!passable(end)) pathErrors++;
            u->step=0; u->at=end; u->left--; traversals++;
        }
    }
    if (markerTicks) markerTicks--;
}
