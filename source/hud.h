#pragma once
#include <nds.h>
#include "village.h"
typedef struct { u16 palette[256]; u8 pixels[256*192]; } Page;
typedef struct { u16 portrait[38*38],small[20*20]; } Medallion;
typedef struct {
    char magic[4];
    Page title,menu;
    u16 panel[256*192];
    Medallion icons[KINDS+ROLES+6];
} Skin;
extern Skin *skin;
void loadSkin(void);
void paintPage(u16 *to,const Page *page);
void hudIcon(u16 *to,int x,int y,int index,bool big);
