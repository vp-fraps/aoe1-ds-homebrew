#include "maps.h"
// Run actual gameplay ticks, without the DS video and audio drivers.
#include "village.h"
#include "save.h"
#include "effects.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

unsigned char walls_bin[CELLS];
void acknowledge(int action) { (void)action; }
void playEffect(int id,int x,int y) { (void)id; (void)x; (void)y; }

static void step(void) {
    assert(game.state==PLAY);
    simulate(); villageTick();
    assert(!pathErrors && population<=COUNT && places<=MAX_PLACES);
    for (int k=0;k<4;k++) assert(stock[k]>=0 && realm.redStock[k]>=0);
    for (int i=0;i<population;i++) {
        assert(passable(units[i].at) && units[i].left<=ROUTE);
        assert(job[i].carry>=0 && job[i].carry<=10);
    }
}

static void waitFor(int ticks) {
    for (int k=0;k<ticks;k++) step();
}

static int build(int kind) {
    chooseClass(false);
    chooseBuilding(kind);
    if (!placing) fprintf(stderr,"Blocked %s: %s\n",siteName[kind],hint);
    assert(placing==kind);
    for (int j=0;j<CELLS;j++) {
        int x=mapX(j),y=mapY(j);
        if (x<205+ORIGIN_X || x>485+ORIGIN_X || y<115+ORIGIN_Y || y>365+ORIGIN_Y || !passable(j)) continue;
        if (buildCell(x,y)<0) continue;
        cameraTo(x,y);
        int p=places;
        villageTap(x-cameraX,y-cameraY,false);
        if (places==p) continue;
        assert(place[p].kind==kind);
        int end=game.time+2200;
        while (place[p].work && game.time<end) step();
        assert(!place[p].work);
        return p;
    }
    fprintf(stderr,"No site for %s\n",siteName[kind]);
    abort();
}

// Select a fresh deposit when the last one depletes. No stock or unit grants.
static void collect(int kind,int target) {
    int end=game.time+110000;
    while (stock[kind-1]<target && game.time<end) {
        int best=2000,p=-1;
        for (int k=1;k<places;k++) {
            Place *q=place+k;
            if (!q->hp || !q->left || q->work || q->red ||
                (q->kind!=kind && !(q->kind==FARM && kind==BERRIES))) continue;
            int d=abs(q->x-place[0].x)+abs(q->y-place[0].y)*2;
            if (d<best) { best=d; p=k; }
        }
        if (p<0 && kind==BERRIES) {
            collect(TREE,woodPrice(FARM));
            p=build(FARM);
        }
        if (p<0) fprintf(stderr,"Depleted %s at %d/%d\n",siteName[kind],stock[kind-1],target);
        assert(p>=0);
        chooseClass(false);
        for (int i=0;i<population;i++) if (units[i].selected) assignWorker(i,p);
        while (place[p].left && stock[kind-1]<target && game.time<end) step();
        // Let the last loads reach the depot even on a completely empty map.
        if (!place[p].left) waitFor(400);
    }
    assert(stock[kind-1]>=target);
}

static void train(int p,int role) {
    int before=countSide(false), prior=0, lost=game.lost;
    for (int i=0;i<population;i++) prior+=!units[i].red && units[i].role==role;
    int starting[4];
    memcpy(starting,stock,sizeof starting);
    focus=p;
    villageAction();
    if (!place[p].queue) fprintf(stderr,"Blocked %s: %s\n",roleName[role],hint);
    assert(place[p].queue==1);
    assert(starting[0]-stock[0]==foodCost[role] && starting[1]-stock[1]==woodCost[role]);
    assert(starting[2]-stock[2]==goldCost[role]);
    cancelRecruit();
    assert(!place[p].queue && !place[p].timer && !memcmp(starting,stock,sizeof stock));
    villageAction();
    waitFor(trainTime(place[p].kind));
    // A red recruit may also appear on this tick. Count our own roles.
    int after=0, expected=before+1-(game.lost-lost);
    for (int i=0;i<population;i++) after+=!units[i].red && units[i].role==role;
    if (after!=prior+1 || countSide(false)!=expected)
        fprintf(stderr,"Role %d before %d after %d, pop %d -> %d, timer %d, losses %d, time %d\n",
                role,prior,after,before,countSide(false),place[p].timer,game.lost,game.time);
    assert(countSide(false)==expected && after==prior+1);
}

static void research(int p) {
    focus=p;
    specialAction();
}

static void advance(int age) {
    collect(BERRIES,ageFood[age]);
    collect(GOLDMINE,ageGold[age]);
    int prior=stock[0],gold=stock[2];
    research(0);
    assert(game.tools && prior-stock[0]==ageFood[age] && gold-stock[2]==ageGold[age]);
    waitFor(game.tools);
    assert(realm.age==age);
    printf("%s reached at %d s, %d deposits\n",ageName[age],game.time/30,deposits);
}

static void saveAndResume(void) {
    game.state=PAUSE;
    detectSaves(true);
    int tick=game.time,era=realm.age;
    assert(writeSave());
    startVillage(false);
    detectSaves(true);
    assert(resumeSave() && game.time==tick && realm.age==era);
}

static void ages(void) {
    startVillage(false);
    assert(population==4 && housing==5 && units[3].role==SCOUT);
    assert(!unlocked(FARM) && !unlocked(STABLE) && !unlocked(ACADEMY));
    assert(unlocked(GRANARY) && unlocked(PIT) && !unlocked(SITE));
    place[0].hp-=10;
    chooseClass(false);
    villageTap(100,82,true);
    waitFor(140);
    assert(place[0].hp==600 && stock[1]==196);
    printf("Four wood spent to repair ten missing forum hit points\n");
    startVillage(false);
    research(0);
    assert(!game.tools && stock[0]==200);
    build(HOUSE);
    assert(housing==9);
    train(0,VILLAGER);
    train(0,VILLAGER);
    train(0,VILLAGER);
    collect(TREE,310);
    build(BARRACKS);
    build(GRANARY);
    assert(!unlocked(FARM) && !unlocked(RANGE));
    advance(TOOL);
    assert(unlocked(MARKET) && unlocked(STABLE) && !unlocked(ACADEMY));
    collect(TREE,970);
    int market=build(MARKET);
    int stable=build(STABLE);
    assert(unlocked(FARM));
    int range=build(RANGE);
    int stone=stock[3],wood=stock[1];
    build(TOWER);
    assert(stock[3]==stone-150 && stock[1]==wood);
    build(PIT);
    collect(BERRIES,250);
    research(siteAt(BARRACKS,false));
    train(stable,SCOUT);
    assert(game.axemen);
    train(range,BOW);
    build(HOUSE);
    train(siteAt(BARRACKS,false),CLUB);
    for(int i=0;i<3;i++){ collect(BERRIES,50); train(0,VILLAGER); }
    assert(countSide(false)==housing);
    // At the cap a rejected queue entry must not deduct its cost.
    int before=stock[0];
    focus=0; villageAction();
    assert(!place[0].queue && stock[0]==before);
    advance(BRONZE);
    assert(unlocked(ACADEMY));
    research(0);
    assert(!game.tools);
    collect(QUARRY,150);
    collect(TREE,490);
    stone=stock[3];
    int school=build(ACADEMY),government=build(GOVERNMENT);
    assert(stone==stock[3] && housing==13);
    build(HOUSE);
    collect(BERRIES,460);
    collect(GOLDMINE,120);
    collect(TREE,250);
    research(market); research(government);
    assert(realm.wheel>0 && realm.architecture>0);
    waitFor(600);
    assert(realm.wheel==-1 && realm.architecture==-1 && place[0].hp==720);
    train(school,HOPLITE);
    train(stable,CAVALRY);
    advance(IRON);
    collect(GOLDMINE,120);
    collect(BERRIES,130);
    train(school,PHALANX);
    train(stable,HEAVY);
    saveAndResume();
    assert(realm.age==IRON && realm.architecture==-1 && realm.wheel==-1);
    chooseClass(true);
    sendTo(425+ORIGIN_X,265+ORIGIN_Y);
    waitFor(500);
    assert(!movingCount());
    cameraTo(400+ORIGIN_X,235+ORIGIN_Y);
    saveAndResume();
    printf("Iron age save, %d units, %d sites, %d ticks, no path errors\n",population,places,game.time);
}

static void bronze(void) {
    startBronze();
    for (int k=HOUSE;k<=TOWER;k++) {
        if (k==PIT || k==SITE || k==FARM) continue;
        bool red=k==RANGE || k==TOWER;
        if (siteAt(k,red)<0) fprintf(stderr,"Missing: %s\n",siteName[k]);
        assert(siteAt(k,red)>=0);
    }
    assert(housing==17 && realm.age==BRONZE && countClass(true,false)==5);
    research(0);
    waitFor(1800);
    assert(realm.age==IRON);
    train(siteAt(STABLE,false),HEAVY);
    train(siteAt(ACADEMY,false),PHALANX);
    chooseClass(true);
    commandAttack(RED_FORUM);
    for (int i=0;i<5000 && game.state==PLAY;i++) step();
    printf("Bronze start: result %d, kills %d, losses %d, rival hp %d after %d s\n",
           game.state,game.kills,game.lost,place[RED_FORUM].hp,game.time/30);
    assert(game.state==WIN);
}

static void opponent(void) {
    startConquest();
    waitFor(7200);
    int trained=realm.redUnits, delivered=realm.redDeposits;
    assert(trained>=3 && game.waves==1 && delivered>0 && stock[0]==200 && !deposits);
    printf("Conquest: %d paid units, %d deliveries at 4 min\n",trained,delivered);
    // Compare the same 4 minutes after removing access to food sources.
    startConquest();
    for (int p=0;p<places;p++) if (goods(place+p) && place[p].x>WIDTH/2)
        place[p].left=place[p].hp=0;
    waitFor(7200);
    printf("After resource denial: %d paid units\n",realm.redUnits);
    assert(realm.redUnits<trained);
    startConquest();
    waitFor(2400);
    int p=siteAt(BARRACKS,true);
    assert(p>=0 && !place[p].work);
    int x=place[p].x,y=place[p].y;
    for (int k=0;k<4;k++) assert(spawn(x,y+15,HEAVY,false)>=0);
    chooseClass(true);
    assert(targetEnemy(x,y-5));
    for (int k=0;k<3000 && place[p].hp;k++) step();
    assert(!place[p].hp && game.state==PLAY && place[RED_FORUM].hp>0);
    commandAttack(RED_FORUM);
    for (int k=0;k<3000 && !game.state;k++) step();
    assert(game.state==WIN);
    printf("Caserne then forum targeted and destroyed\n");
    startConquest();
    int tower=addPlace(TOWER,460+ORIGIN_X,240+ORIGIN_Y,0,0);
    int enemy=spawn(490+ORIGIN_X,245+ORIGIN_Y,CLUB,true);
    assert(enemy>=0 && tower>=0);
    int before=units[enemy].hp;
    step();
    assert(units[enemy].hp==before-3);
    printf("Tower range and damage OK\n");
}

static void randomMaps(void) {
    for (int type=LAND;type<=LAKES;type++) {
        for (int i=1;i<=9999;i++) {
            // Multiplication by 89 gives a permutation of all non-zero seeds.
            int seed=(i*89)%10000;
            newWorld(type,seed,false);
            assert(population==8 && countSide(false)==4 && units[3].role==SCOUT);
            assert(knownArea>0 && knownArea<VCOL*VROW/2);
            assert(visibility(place[0].x,place[0].y)==2);
            assert(!visibility(place[RED_FORUM].x,place[RED_FORUM].y));
            int own[4]={0},red[4]={0};
            for (int p=1;p<places;p++) if (goods(place+p) && place[p].kind!=GAZELLE && place[p].hp) {
                Place *q=place+p;
                assert(q->kind>=BERRIES && q->kind<=QUARRY);
                if (q->x<WIDTH/2) own[q->kind-1]+=q->left;
                else red[q->kind-1]+=q->left;
            }
            if (own[0]<450 || own[1]<1200 || own[2]<800 || own[3]<500)
                fprintf(stderr,"Map %d:%d resources %d/%d/%d/%d\n",type,seed,own[0],own[1],own[2],own[3]);
            assert(own[0]>=450 && own[1]>=1200 && own[2]>=800 && own[3]>=500);
            for (int j=0;j<4;j++) {
                assert(own[j]==red[j]);
                assert(place[j+1].left>0);
            }
            int x=place[RED_FORUM].x,y=place[RED_FORUM].y;
            chooseClass(false); sendTo(x,y);
            if (i>128) {
                for (int k=0;k<4;k++) simulate();
                assert(!pathErrors && !units[0].pending && units[0].left);
                continue;
            }
            waitFor(1000);
            assert(visibility(x,y)>0);
            if (i<=12) {
                newWorld(type,seed,true);
                int deer=siteAt(GAZELLE,false);
                assert(deer>0);
                chooseClass(false);
                for (int j=0;j<3;j++) assignWorker(j,deer);
                for (int k=0;k<2000 && !deposits;k++) step();
                assert(place[deer].hp<=1 && deposits && stock[0]>200);
            }
            if (i==1) {
                newWorld(type,seed,false); waitFor(2400);
                assert(realm.redDeposits && siteAt(BARRACKS,true)>0);
                unsigned area=knownArea;
                saveAndResume();
                assert(atlas.seed==(unsigned)seed && knownArea>=area && atlas.type==(unsigned)type);
            }
        }
        printf("9999 generated, route checked, 128 full crossings, type %d\n",type);
    }
}

static void workers(void) {
    startVillage(false);
    assert(idleWorker(0) && idleWorker(1) && idleWorker(2));
    specialAction();
    assert(units[0].selected && selectionCount()==1);
    specialAction();
    assert(units[1].selected && selectionCount()==1);
    assignWorker(2,TREE);
    assert(!idleWorker(2));
    specialAction();
    assert(units[0].selected && selectionCount()==1);
    units[1].pending=true;
    specialAction();
    assert(units[0].selected && selectionCount()==1);
}

static void economyChecks(void) {
    // The four village starts and resource orders are exercised via screen
    // coordinates. Every eligible unit keeps its selection on a right-click.
    static const int sites[][2]={{140,60},{40,58},{40,140},{140,140}};
    for (int kind=BERRIES;kind<=QUARRY;kind++) {
        startVillage(false);
        assert(!selectionCount() && orders==0 && !movingCount());
        villageTap(70,115,false);
        assert(units[0].selected && selectionCount()==1);
        int x=sites[kind-1][0],y=sites[kind-1][1];
        villageTap(x,y,false);
        assert(!orders && !selectionCount() && focus==kind);
        villageTap(70,115,false);
        villageTap(x,y,true);
        assert(job[0].task==HARVEST && job[0].site==kind && orders==1);
        int depotKind=kind==BERRIES?GRANARY:PIT;
        // Isolated fixture. Put a second drop site immediately next to the worker.
        int depot=addPlace(depotKind,place[kind].x,place[kind].y+10,0,0);
        int before=stock[kind-1];
        for (int n=0;n<1600 && !deposits;n++) step();
        assert(deposits==1 && stock[kind-1]==before+10 && lastDelivery==depotKind);
        assert(job[0].task==HARVEST && job[0].site==kind && job[0].drop==depot);
        // A depot that falls en route must redirect the same load to the forum.
        for (int n=0;n<1000 && job[0].task!=DROP;n++) step();
        assert(job[0].task==DROP && job[0].drop==depot);
        place[depot].hp=0;
        for (int n=0;n<600 && deposits==1;n++) step();
        assert(deposits==2 && lastDelivery==FORUM && stock[kind-1]==before+20);
    }
    startVillage(false);
    chooseClass(false);
    chooseBuilding(FARM);
    assert(!placing && stock[1]==200);
    build(GRANARY);
    assert(!unlocked(FARM));
    collect(TREE,350);
    build(BARRACKS);
    advance(TOOL);
    build(MARKET);
    int farm=build(FARM);
    assert(place[farm].left==250 && farmYield(IRON)==250);
    // Fill the small site pool. References must survive reclamation.
    startVillage(false);
    while (places<MAX_PLACES) assert(addPlace(TREE,place[1].x,place[1].y,100,0)>=0);
    assert(!spaceForSite());
    int old=MAX_PLACES-1;
    place[old].hp=place[old].left=0;
    job[0].task=DROP;
    job[0].site=old;
    assert(!spaceForSite());
    job[0].task=IDLE;
    job[0].carry=4;
    assert(!spaceForSite());
    job[0].carry=0;
    dispatch.flag[0]=(Rally){34,old+1};
    assert(spaceForSite() && addPlace(HOUSE,place[1].x,place[1].y,0,0)==old);
    assert(!dispatch.flag[0].site && dispatch.flag[0].tile==34);
    assert(!spaceForSite() && places==MAX_PLACES);
    // A hit can interrupt a builder still carrying resources. On recovery
    // the AI should drop them, not try to repair a fully intact building.
    startConquest();
    int worker=population-1;
    int house=addPlace(HOUSE,place[RED_FORUM].x+70,place[RED_FORUM].y,0,0);
    place[house].red=true;
    assert(units[worker].red && units[worker].role==VILLAGER);
    job[worker]=(Job){.site=house,.kind=TREE,.carry=4};
    step();
    assert(job[worker].task==DROP && job[worker].drop==RED_FORUM);
    for (int n=0;n<400 && job[worker].carry;n++) step();
    assert(!job[worker].carry && realm.redDeposits);
    printf("Four resources, lost depots, farms, site reuse, interrupted cargo OK\n");
}

static void economiesOnMaps(void) {
    int raids=0,trained=0,deliveries=0;
    const int count=12;
    for (int type=LAND;type<=LAKES;type++) {
        for (int i=0;i<count;i++) {
            int seed=(1997+379*i)%10000;
            newWorld(type,seed,false);
            waitFor(7200);
            if (!realm.redDeposits || !realm.redUnits || !game.waves)
                fprintf(stderr,"Idle AI %d:%d, %d deposits, %d trained, %d waves\n",
                        type,seed,realm.redDeposits,realm.redUnits,game.waves);
            assert(realm.redDeposits>0 && realm.redUnits>0);
            trained+=realm.redUnits;
            deliveries+=realm.redDeposits;
            if (game.waves) raids++;
        }
    }
    printf("36 four-minute starts: %d raids, %d paid units and %d deliveries\n",raids,trained,deliveries);
    assert(raids==count*3);
}

static void humanMatch(void) {
    for (int guest=0;guest<2;guest++) {
        startDuel(guest);
        assert(guestView==guest && !place[0].red && place[RED_FORUM].red);
        if (guest) swapCamp();
        assert(population==12 && !game.waves && countSide(false)==countSide(true));
        for (int side=0;side<2;side++) {
            assert(!place[0].queue && stock[0]==500);
            focus=0;
            villageAction(); villageAction(); cancelRecruit();
            assert(place[0].queue==1 && stock[0]==450);
            int k=side?GOLDMINE:TREE,p=-1;
            for (int t=1;t<places;t++) if (place[t].kind==k && (place[t].x>WIDTH/2)==side) { p=t; break; }
            assert(p>=0);
            rallyMode();
            villageTap(place[p].x-cameraX,place[p].y-cameraY-6,true);
            assert(!aiming && dispatch.flag[0].site==p+1);
            chooseClass(false);
            swapCamp();
        }
        waitFor(1400);
        assert(population==14 && !game.waves && !realm.redUnits && realm.redStock[2]>250 && stock[1]>500);
        assert(!units[12].red && units[13].red && job[12].kind==TREE && job[13].kind==GOLDMINE);
        assert(selectionCount()==3);
        if (guest) swapCamp();
        chooseClass(true);
        assert(selectionCount()==3);
        specialAction();
        if (guest) swapCamp();
        for (int k=0;k<11000 && game.state==PLAY;k++) step();
        printf("Duel %d: result %d, time %d, hits %d, losses %d / %d\n",guest,game.state,game.time,game.hits,game.lost,game.kills);
        assert(game.hits && !game.waves && (game.lost || game.kills));
        int state=game.state;
        swapCamp();
        assert((state==PLAY && game.state==PLAY) || state+game.state==WIN+LOSS);
    }
}

static void flank(void) {
    // Send the defending army to the outer flank. Each guest then has to
    // cross the river and take the undefended forum using ordinary orders.
    for (int side=0;side<2;side++) {
        startDuel(false);
        if (side) swapCamp();
        chooseClass(true);
        villageTap(side?244:12,95,true);
        assert(orders && movingCount());
        if (side) swapCamp();
        waitFor(240);
        if (!side) swapCamp();
        chooseClass(true);
        specialAction();
        if (!side) swapCamp();
        for (int k=0;k<6500 && game.state==PLAY;k++) step();
        printf("Flank %d: result %d, time %d, hits %d, forum HP %d/%d\n",
               side,game.state,game.time,game.hits,place[0].hp,place[RED_FORUM].hp);
        assert(game.state==(side?WIN:LOSS));
    }
}

int main(int argc,char **argv) {
    setbuf(stdout,NULL);
    FILE *f=fopen("assets/walls.bin","rb");
    assert(f && fread(walls_bin,1,CELLS,f)==CELLS);
    fclose(f);
    humanMatch();
    flank();
    workers();
    economyChecks();
    bronze();
    opponent();
    ages();
    if (argc<2 || strcmp(argv[1],"--quick")) { economiesOnMaps(); randomMaps(); }
    return 0;
}
