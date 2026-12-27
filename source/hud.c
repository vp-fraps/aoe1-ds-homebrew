// The PC converter supplies the optional menu art in one private file.
#include "hud.h"
#include "save.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Skin *skin;
_Static_assert(sizeof(Skin)==315652,"Unexpected HUD layout");

void loadSkin(void) {
    FILE *f=canSave?fopen("fat:/RIVESUI.BIN","rb"):NULL;
    if (!f) return;
    Skin *p=malloc(sizeof *p);
    if (p && fread(p,1,sizeof *p,f)==sizeof *p && fgetc(f)==EOF && !memcmp(p->magic,"HUD1",4)) {
        skin=p;
        DC_FlushRange(p,sizeof *p);
    } else free(p);
    fclose(f);
}

void paintPage(u16 *to,const Page *page) {
    for (int i=0;i<256*192;i++) to[i]=page->palette[page->pixels[i]];
}

void hudIcon(u16 *to,int x,int y,int index,bool big) {
    if (!skin || (unsigned)index>=KINDS+ROLES+6) return;
    const Medallion *icon=skin->icons+index;
    const u16 *img=big?icon->portrait:icon->small;
    int w=big?38:20;
    for (int j=0;j<w;j++) {
        for (int k=0;k<w;k++) to[x+k+256*(y+j)]=*img++;
    }
}
