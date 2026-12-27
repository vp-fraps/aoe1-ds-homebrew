#include "maps.h"
// A pair of independently readable save slots. A partial write leaves the
// previous slot intact. No graphics, executable addresses or emulator state.
#include "save.h"
#include "village.h"
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <stddef.h>

typedef struct {
    uint32_t signature,size,revision,checksum;
    Match game;
    int population,places,housing,training,stock[4],deposits;
    int x,y;
    unsigned orders,steps;
    Place place[MAX_PLACES];
    Unit units[COUNT];
    Job job[COUNT];
    Realm realm;
    Atlas atlas;
    Dispatch dispatch;
} Snapshot;
static Snapshot snap;
#ifndef SAVE_PREFIX
#define SAVE_PREFIX "fat:/"
#endif
static const char *const paths[]={SAVE_PREFIX "AOE1A.SAV",SAVE_PREFIX "AOE1B.SAV"};
static int lastSlot;
static bool foreign[2];
uint32_t saveSerial, saveOffset, saveLength;
bool canSave;

static uint32_t checksum(void) {
    // Detect truncated files and accidental changes, not an authentication tag.
    const uint8_t *p=(const uint8_t *)&snap;
    uint32_t h=2166136261u;
    for (unsigned i=0;i<snap.size;i++) if (i<12 || i>=16) h=(h^p[i])*16777619u;
    return h;
}

static bool valid(void) {
    if (snap.atlas.type>LAKES || snap.atlas.visible>1 ||
        (snap.atlas.type && (!snap.realm.conquest || snap.atlas.seed>9999))) return false;
    if (snap.signature!=0x53314541 || !snap.revision ||
        (unsigned)snap.realm.age>IRON || (unsigned)snap.realm.redAge>IRON ||
        (snap.realm.age==IRON && snap.game.tools) || (unsigned)snap.realm.conquest>2 ||
        (snap.realm.conquest && !snap.game.battle) || snap.population<0 || snap.population>COUNT ||
        snap.places<6 || snap.places>MAX_PLACES || snap.game.state!=PLAY ||
        snap.x<0 || snap.x>WIDTH-256 || snap.y<0 || snap.y>HEIGHT-192 ||
        snap.place[0].kind!=FORUM || !snap.place[0].hp) return false;
    if (snap.game.battle && (!snap.place[RED_FORUM].red || snap.place[RED_FORUM].kind!=FORUM)) return false;
    for (int i=0;i<snap.places;i++) {
        Place *q=&snap.place[i];
        Rally flag=snap.dispatch.flag[i];
        if (flag.tile>CELLS || flag.site>snap.places || (flag.site && !flag.tile)) return false;
        if ((unsigned)q->kind>=KINDS || (unsigned)q->x>=WIDTH || (unsigned)q->y>=HEIGHT ||
            (unsigned)q->queue>5 || (unsigned)q->hp>(unsigned)durability[q->kind]*6/5 ||
            (q->queue && (q->red || recruitRole(q)<0 || q->timer<1))) return false;
    }
    for (int i=0;i<snap.population;i++) {
        Unit *u=snap.units+i;
        Job *j=snap.job+i;
        if (u->role>=ROLES || u->hp<=0 || u->hp>240 || u->heading< -4 || u->heading>4 ||
            u->at>=CELLS || u->dest>=CELLS || u->left>ROUTE || u->step>=10 ||
            (u->step && !u->left) || u->objective< -1-snap.population || u->objective>snap.places ||
            (unsigned)j->site>=(unsigned)snap.places || (unsigned)j->drop>=(unsigned)snap.places ||
            (unsigned)j->task>REPAIR || (unsigned)j->kind>QUARRY ||
            ((j->carry || j->task==DROP) && j->kind<BERRIES)) return false;
        for (unsigned k=0;k<u->left;k++) if (u->path[k]>=CELLS) return false;
    }
    return true;
}

static bool readSlot(int n) {
    errno=0;
    FILE *f=fopen(paths[n],"rb");
    if (!f) { foreign[n]=errno!=ENOENT; return false; }
    memset(&snap,0,sizeof snap);
    size_t read=fread(&snap,1,sizeof snap,f);
    bool exact=read==sizeof snap && snap.size==read && fgetc(f)==EOF;
    fclose(f);
    foreign[n]=read<4 || snap.signature!=0x53314541;
    if (!exact || foreign[n] || snap.checksum!=checksum()) return false;
    return valid();
}

void detectSaves(bool available) {
    canSave=available;
    saveSerial=0;
    lastSlot=-1;
    if (!available) return;
    for (int n=0;n<2;n++) {
        if (readSlot(n) && snap.revision>saveSerial) {
            saveSerial=snap.revision;
            lastSlot=n;
        }
    }
}

bool writeSave(void) {
    if (!canSave || game.state!=PAUSE || !village || duel) return false;
    int n=lastSlot==0?1:0;
    if (lastSlot<0 && foreign[n]) n=1;
    if (foreign[n]) return false;
    memset(&snap,0,sizeof snap);
    snap.signature=0x53314541;
    snap.size=sizeof snap;
    snap.revision=saveSerial+1;
    snap.game=game;
    snap.realm=realm;
    snap.atlas=atlas;
    snap.dispatch=dispatch;
    snap.game.state=PLAY;
    snap.population=population; snap.places=places; snap.housing=housing;
    snap.training=training; snap.deposits=deposits;
    snap.x=cameraX; snap.y=cameraY; snap.orders=orders; snap.steps=traversals;
    memcpy(snap.stock,stock,sizeof stock);
    memcpy(snap.place,place,sizeof place);
    memcpy(snap.job,job,sizeof job);
    memcpy(snap.units,units,sizeof units);
    snap.checksum=checksum();
    if (!valid()) return false;
    FILE *f=fopen(paths[n],"wb");
    if (!f) return false;
    bool ok=fwrite(&snap,1,sizeof snap,f)==sizeof snap;
    if (fclose(f)!=0 || !ok || !readSlot(n) || snap.revision!=saveSerial+1) return false;
    lastSlot=n;
    saveSerial=snap.revision;
    // The PC front end can persist the verified file beyond its temporary SD.
    saveOffset=(uintptr_t)&snap-0x02000000u;
    saveLength=sizeof snap;
    return true;
}

bool resumeSave(void) {
    if (lastSlot<0 || !readSlot(lastSlot)) return false;
    if (snap.atlas.type) newWorld(snap.atlas.type,snap.atlas.seed,snap.atlas.visible);
    else startVillage(snap.game.battle);
    population=0;
    for (int p=1;p<snap.places;p++) {
        if (snap.game.battle && p==RED_FORUM) continue;
        Place *q=&snap.place[p];
        if (q->hp && !goods(q) && !setObstacle(q->x,q->y,true)) return false;
    }
    realm=snap.realm;
    game=snap.game; places=snap.places; population=snap.population;
    housing=snap.housing; training=snap.training; deposits=snap.deposits;
    cameraX=snap.x; cameraY=snap.y; traversals=snap.steps; orders=snap.orders;
    memcpy(stock,snap.stock,sizeof stock);
    memcpy(place,snap.place,sizeof place);
    memcpy(job,snap.job,sizeof job);
    dispatch=snap.dispatch;
    memcpy(units,snap.units,sizeof units);
    atlas=snap.atlas;
    knownArea=0;
    updateSight();
    cancelAction();
    return true;
}
