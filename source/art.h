#pragma once
#include <nds.h>
#include "village.h"
#include "terrain.h"

void loadArt(void);
extern u16 ground[GROUND_WORDS];
bool hasArt(void);
const u16 *siteArt(int kind);
unsigned drawWorkers(void);
void refreshTerrain(bool randomMap);
const u16 *grove(const Place *site);
bool drawWildlife(u16 *to,const Place *q,int x,int y);
