#pragma once
#include <stdbool.h>
#include <stdint.h>
enum { N=64, CELLS=N*N, COUNT=100, ROUTE=192, WIDTH=N*20, HEIGHT=N*10, STEPS=8,
       FIXED_WIDTH=960, FIXED_HEIGHT=480,
       ORIGIN_X=(WIDTH-FIXED_WIDTH)/2, ORIGIN_Y=(HEIGHT-FIXED_HEIGHT)/2 };
typedef struct {
    uint16_t at, dest, path[ROUTE];
    int x,y;
    unsigned left,step;
    bool selected, pending, flip;
    int8_t heading;
    bool red, assault;
    uint8_t role;
    int hp,cooldown,strike,hit,aimX,aimY,objective;
} Unit;

extern Unit units[COUNT];
extern int population;
bool passable(int tile);
bool setObstacle(int x,int y,bool block);
void villageGrid(bool enable);
void removeUnit(int i);
void routeUnit(int i,int tile);
int walkDistance(int start,int end,int limit);
extern int cameraX,cameraY,markerX,markerY,markerTicks,lastGroup;
extern unsigned pathErrors, orders, traversals;
extern unsigned fieldsBuilt, sharedPaths, individualPaths;
static inline int mapX(int i) { return WIDTH/2+10*(i%N-i/N); }
static inline int mapY(int i) { return 5+5*(i%N+i/N); }
static inline int clamp(int x,int a,int b) { return x<a?a:x>b?b:x; }
void resetWorld(void);
void moveCamera(int dx,int dy);
void selectGroup(int group);
void selectArea(int x0,int y0,int x1,int y1);
void tap(int x,int y);
void sendTo(int x,int y);
void recenter(void);
void simulate(void);
unsigned movingCount(void);
unsigned selectionCount(void);
