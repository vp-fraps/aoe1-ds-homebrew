#pragma once
#include "sim.h"
enum { GRASS, EARTH, SEA, BEACH, FORD, TERRAIN_COUNT };
enum { LAND=1, RIVERS, LAKES, VCOL=WIDTH/8, VROW=HEIGHT/8 };
typedef struct {
    unsigned seed,type,visible;
    uint8_t explored[VCOL*VROW];
} Atlas;
extern Atlas atlas;
extern uint8_t biome[CELLS],sight[VCOL*VROW];
extern unsigned knownArea, mapRevision;
void newWorld(unsigned type,unsigned seed,bool visible);
void updateSight(void);
void fixedWorld(void);
static inline int visibility(int x,int y) {
    if (!atlas.type || atlas.visible) return 2;
    if ((unsigned)x>=WIDTH || (unsigned)y>=HEIGHT) return 0;
    int k=x/8+y/8*VCOL;
    return sight[k]?2:atlas.explored[k];
}
