#include "maps.h"
// The other settlement uses the same harvest, deposits, obstacles and builders.
#include "village.h"
#include <stdlib.h>

static void deposit(int kind,int x,int y,int left) {
    x+=ORIGIN_X; y+=ORIGIN_Y;
    // When importing a previous save, preserve any construction on the site.
    for (int p=0;p<places;p++) {
        Place *q=place+p;
        if (q->x==x && q->y==y) return;
        if (!goods(q) && q->hp && abs(x-q->x)+abs(y-q->y)*2<43) return;
    }
    addPlace(kind,x,y,left,0);
}

void addFrontier(void) {
    static const int gold[][2]={{275,154},{225,243},{295,344},{560,337},{701,215}};
    static const int trees[][2]={{228,189},{200,263},{270,318},{343,378},{438,369},
                                 {666,294},{704,253},{605,165},{551,312}};
    for (unsigned i=0;i<sizeof gold/sizeof gold[0];i++)
        deposit(GOLDMINE,gold[i][0],gold[i][1],250);
    for (unsigned i=0;i<sizeof trees/sizeof trees[0];i++)
        deposit(TREE,trees[i][0],trees[i][1],150);
    deposit(BERRIES,575,157,150);
    deposit(BERRIES,732,232,150);
    deposit(QUARRY,260,312,300);
    deposit(QUARRY,708,294,300);
}

void startConquest(void) {
    startVillage(true);
    realm.conquest=1;
    for (int k=0;k<4;k++) realm.redStock[k]=stock[k];
    game.raid=7200;
    for (int i=0;i<3;i++) spawn(610+ORIGIN_X+i*20,255+ORIGIN_Y,VILLAGER,true);
    message("CONQUETE   LE VILLAGE ROUGE SE DEVELOPPE");
}

// A second starting position for a quick match, using the same economy.
static void settlementSite(int kind,int x,int y,bool red) {
    x+=ORIGIN_X; y+=ORIGIN_Y;
    for (int p=1;p<places;p++) {
        Place *q=place+p;
        if (goods(q) && abs(x-q->x)+abs(y-q->y)*2<43) q->hp=q->left=0;
    }
    if (!setObstacle(x,y,true)) return;
    int p=addPlace(kind,x,y,0,0);
    place[p].red=red;
    if (!red) housing+=roomFor(kind);
}

void startBronze(void) {
    startConquest();
    realm.conquest=2;
    realm.age=BRONZE;
    realm.redAge=TOOL;
    game.toolAge=game.axemen=true;
    game.raid=3600;
    stock[0]=1200; stock[1]=450; stock[2]=950;
    settlementSite(STABLE,340,215,false);
    settlementSite(ACADEMY,360,165,false);
    settlementSite(GRANARY,260,215,false);
    settlementSite(HOUSE,300,185,false);
    settlementSite(HOUSE,260,175,false);
    settlementSite(HOUSE,260,275,false);
    settlementSite(MARKET,360,295,false);
    settlementSite(GOVERNMENT,300,275,false);
    settlementSite(BARRACKS,420,315,false);
    settlementSite(BARRACKS,600,185,true);
    settlementSite(RANGE,680,205,true);
    settlementSite(HOUSE,680,275,true);
    settlementSite(HOUSE,620,305,true);
    settlementSite(TOWER,560,215,true);
    spawn(370+ORIGIN_X,250+ORIGIN_Y,VILLAGER,false);
    spawn(400+ORIGIN_X,265+ORIGIN_Y,CAVALRY,false);
    spawn(422+ORIGIN_X,255+ORIGIN_Y,CAVALRY,false);
    spawn(380+ORIGIN_X,270+ORIGIN_Y,HOPLITE,false);
    spawn(448+ORIGIN_X,245+ORIGIN_Y,BOW,false);
    spawn(578+ORIGIN_X,228+ORIGIN_Y,BOW,true);
    spawn(588+ORIGIN_X,260+ORIGIN_Y,BOW,true);
    spawn(620+ORIGIN_X,220+ORIGIN_Y,CLUB,true);
    cameraTo(376+ORIGIN_X,224+ORIGIN_Y);
}

static int nearestResource(int kind) {
    int index=-1,best=999;
    for (int p=0;p<places;p++) {
        Place *q=place+p;
        if (!q->hp || q->work || !q->left || q->x<WIDTH/2) continue;
        if (q->kind!=kind && !(kind==BERRIES && q->red && q->kind==FARM)) continue;
        int d=abs(place[RED_FORUM].x-q->x)+abs(place[RED_FORUM].y-q->y)*2;
        if (d<best) { best=d; index=p; }
    }
    return index;
}

static int startSite(int kind) {
    if (!spaceForSite() || realm.redStock[1]<woodPrice(kind) || realm.redStock[3]<stonePrice(kind)) return -1;
    static const int plots[][2]={{660,205},{610,190},{600,270},{670,235},
        {540,235},{590,310},{650,165},{700,285},{610,335},{545,175}};
    unsigned fixed=atlas.type?0:sizeof plots/sizeof plots[0];
    for (unsigned k=0;k<fixed+49;k++) {
        int a=k<fixed?plots[k][0]+ORIGIN_X:place[RED_FORUM].x+((int)((k-fixed)%7)-3)*40;
        int b=k<fixed?plots[k][1]+ORIGIN_Y:place[RED_FORUM].y+((int)((k-fixed)/7)-3)*20;
        if (a<WIDTH/2+20) continue;
        int cell=siteCell(a,b,true);
        if (cell<0) continue;
        int x=mapX(cell),y=mapY(cell);
        if (kind!=FARM && !setObstacle(x,y,true)) continue;
        int p=addPlace(kind,x,y,kind==FARM?farmYield(realm.redAge):0,kind==HOUSE?480:kind==FARM?360:900);
        place[p].red=true;
        place[p].hp=durability[kind];
        realm.redStock[1]-=woodPrice(kind);
        realm.redStock[3]-=stonePrice(kind);
        landDirty=true;
        return p;
    }
    return -1;
}

static bool redTrains(int p,int role) {
    int *s=realm.redStock;
    if (p<0 || place[p].work || s[0]<foodCost[role] || s[1]<woodCost[role] || s[2]<goldCost[role]) return false;
    if (spawn(place[p].x,place[p].y+20,role,true)<0) return false;
    s[0]-=foodCost[role]; s[1]-=woodCost[role]; s[2]-=goldCost[role];
    if (role!=VILLAGER) realm.redUnits++;
    realm.redTimer=role==VILLAGER?TRAIN_TIME:1350;
    return true;
}

static void manageSettlement(void) {
    int food=nearestResource(BERRIES),wood=nearestResource(TREE),gold=nearestResource(GOLDMINE);
    int works=-1,houses=0,workers=0,soldiers=0,builder=-1,lumber=0,miners=0;
    for (int p=0;p<places;p++) if (place[p].red && place[p].hp) {
        if (place[p].work) works=p;
        else if (place[p].kind==HOUSE) houses++;
    }
    for (int i=0;i<population;i++) if (units[i].red) {
        if (units[i].role) { soldiers++; continue; }
        workers++;
        Job *j=job+i;
        if (j->task==BUILD) builder=i;
        else if (j->task!=IDLE && j->kind==TREE) lumber++;
        else if (j->task!=IDLE && j->kind==GOLDMINE) miners++;
    }
    int barracks=siteAt(BARRACKS,true),range=siteAt(RANGE,true);
    int mill=siteAt(GRANARY,true),stable=siteAt(STABLE,true);
    int room=4+4*houses-workers-soldiers;
    if (workers && works<0) {
        if (!houses || (room<=1 && houses<3)) works=startSite(HOUSE);
        else if (barracks<0) works=startSite(BARRACKS);
        else if (mill<0) works=startSite(GRANARY);
        else if (food<0) works=startSite(FARM);
        else if (realm.redAge && range<0) works=startSite(RANGE);
        else if (realm.redAge && stable<0) works=startSite(STABLE);
    }
    for (int i=0;i<population;i++) {
        Unit *u=units+i; Job *j=job+i;
        if (!u->red || u->role || u->assault || u->hit || j->task==BUILD) continue;
        if (u->left || u->pending) continue;
        if (j->carry) {
            if (j->task==IDLE) returnCargo(i);
            continue;
        }
        if (builder<0 && works>=0) {
            assignWorker(i,works); builder=i; continue;
        }
        // Rebalance only after delivery. Enough reserves for a castle-age
        // upgrade free the miner to help with food and wood again.
        if (j->task!=IDLE && j->task!=HARVEST) continue;
        if (j->task==HARVEST && j->kind==TREE && realm.redStock[1]<350) continue;
        if (j->task==HARVEST && j->kind==GOLDMINE && realm.redStock[2]<350) continue;
        if (wood>=0 && ((!lumber && realm.redStock[1]<300) || food<0)) {
            assignWorker(i,wood); lumber++;
        } else if (gold>=0 && !miners && workers>=4 && realm.redStock[2]<300) {
            assignWorker(i,gold); miners++;
        } else if (food>=0 && (j->task==IDLE || j->kind!=BERRIES)) assignWorker(i,food);
    }
    if (realm.redAge<BRONZE) {
        int first=realm.redAge==STONE?barracks:stable;
        int second=realm.redAge==STONE?mill:range;
        int next=realm.redAge+1;
        if (first>=0 && second>=0 && !place[first].work && !place[second].work &&
            realm.redStock[0]>=ageFood[next]+50 && realm.redStock[2]>=ageGold[next]) {
            realm.redStock[0]-=ageFood[next];
            realm.redStock[2]-=ageGold[next];
            realm.redAge=next;
            message(next==TOOL?"LES ROUGES PASSENT A L AGE DE L OUTIL":"LES ROUGES PASSENT AU BRONZE");
        }
    }
    if (room<=0 || realm.redTimer) return;
    if (workers<4 || (workers<6 && realm.redUnits>=2)) {
        redTrains(RED_FORUM,VILLAGER);
        return;
    }
    if (soldiers>=8 || barracks<0 || place[barracks].work) return;
    if (realm.redAge>=BRONZE && !(realm.redUnits%3) && redTrains(stable,CAVALRY)) return;
    if (realm.redAge && realm.redUnits%3==2 && redTrains(range,BOW)) return;
    redTrains(barracks,CLUB);
}

void opponentTick(void) {
    if (realm.redTimer) realm.redTimer--;
    if (!realm.redThink) {
        manageSettlement();
        realm.redThink=29;
    } else realm.redThink--;
    if (game.time<game.raid) return;
    int sent=0,guard=0;
    for (int i=0;i<population;i++) {
        Unit *u=units+i;
        if (!u->red || !u->role || u->objective==1) continue;
        if (!guard++) continue;
        march(i,0);
        if (++sent>=3+game.waves/2) break;
    }
    game.raid=game.time+(sent?3600:900);
    if (sent) {
        game.waves++;
        message("ALERTE   L ARMEE ROUGE APPROCHE");
    }
}
