#include "maps.h"
#include "village.h"
#include "effects.h"
#include <stdlib.h>
#include <string.h>

bool village,landDirty,menu;
int placing,places,housing,training,stock[4],deposits,focus;
Place place[MAX_PLACES];
Job job[COUNT];
Dispatch dispatch;
bool aiming;
int lastDelivery;
Match game;
const char *hint;
unsigned notice;
int tapped=-1,tapTime;

const char *const siteName[KINDS]={"FORUM","BAIES","PALMIER","OR","PIERRE","HABITATION",
    "GRENIER","PUITS DE STOCKAGE","CHANTIER","CASERNE","ARCHERIE","MARCHE","FERME","ECURIE","ACADEMIE","GOUVERNEMENT","TOUR","GAZELLE"};
const int price[KINDS]={0,0,0,0,0,30,120,120,0,125,150,150,75,150,200,175,150};
const int durability[KINDS]={600,1,1,1,1,75,350,350,1,350,350,350,50,350,350,350,100,10};

const int buildMenu[2][8]={
    { HOUSE,GRANARY,PIT,BARRACKS,RANGE,MARKET,FARM,-1 },
    { STABLE,TOWER,ACADEMY,GOVERNMENT,-1,-1,-1,-1 }
};
int woodPrice(int kind) { return kind==TOWER?0:price[kind]; }
int stonePrice(int kind) { return kind==TOWER?price[kind]:0; }
int farmYield(int age) { (void)age; return 250; }

Realm realm;
int menuPage;
const char *const ageName[4]={"AGE DE PIERRE","AGE DE L OUTIL","AGE DU BRONZE","AGE DU FER"};
const char *const roleName[ROLES]={"VILLAGEOIS","GUERRIER","ARCHER","ECLAIREUR","CAVALIER","HOPLITE","PHALANGE","CAVALIER LOURD"};
const int ageFood[4]={0,500,800,1000},ageGold[4]={0,0,0,800};
const int foodCost[ROLES]={50,50,40,100,70,60,60,70};
const int woodCost[ROLES]={0,0,20,0,0,0,0,0};
const int goldCost[ROLES]={0,0,0,0,80,40,40,80};

int hpLimit(const Place *q) {
    int hp=durability[q->kind];
    if ((q->red?otherArchitecture:realm.architecture)==-1 && !goods(q)) hp+=hp/5;
    return hp;
}

int recruitRole(const Place *q) {
    int era=q->red?realm.redAge:realm.age;
    switch (q->kind) {
        case FORUM:return VILLAGER;
        case BARRACKS:return CLUB;
        case RANGE:return BOW;
        case STABLE:return era==IRON?HEAVY:era==BRONZE?CAVALRY:SCOUT;
        case ACADEMY:return era==IRON?PHALANX:HOPLITE;
        default:return -1;
    }
}

int siteAt(int kind,bool red) {
    for (int p=0;p<places;p++) if (place[p].kind==kind && place[p].red==red && place[p].hp) return p;
    return -1;
}

void message(const char *msg) { hint=msg; notice=90; }

int countSide(bool red) {
    int n=0;
    for (int i=0;i<population;i++) n+=units[i].red==red;
    return n;
}

int countClass(bool soldiers,bool selected) {
    int n=0;
    for (int i=0;i<population;i++) {
        Unit *u=units+i;
        n+=!u->red && (!selected || u->selected) && (u->role!=VILLAGER)==soldiers;
    }
    return n;
}

void chooseClass(bool soldiers) {
    cancelAction();
    for (int i=0;i<population;i++)
        units[i].selected=!units[i].red && (units[i].role!=VILLAGER)==soldiers;
}

void cameraTo(int x,int y) {
    cameraX=x-128; cameraY=y-96;
    moveCamera(0,0);
}

int nearestTile(int x,int y,int skip) {
    // Spiral out in map coordinates instead of scanning the entire map for each unit.
    int a=clamp((2*(y-5)+x-WIDTH/2+10)/20,0,N-1);
    int b=clamp((2*(y-5)-x+WIDTH/2+10)/20,0,N-1);
    int best=-1,dist=100000;
    for (int r=0;r<N;r++) {
        for (int v=b-r;v<=b+r;v++) for (int h=a-r;h<=a+r;h++) {
            if ((unsigned)v>=N || (unsigned)h>=N || (abs(v-b)!=r && abs(h-a)!=r)) continue;
            int p=h+v*N;
            if (!passable(p)) continue;
            int d=abs(mapX(p)-x)+2*abs(mapY(p)-y);
            if (d>=dist) continue;
            bool used=false;
            for (int i=0;i<population;i++) if (i!=skip && units[i].dest==p) { used=true; break; }
            if (!used) { best=p; dist=d; }
        }
        if (best>=0 && r>=1) break;
    }
    return best;
}

int spawn(int x,int y,int role,bool red) {
    if (population>=COUNT || countSide(red)>=50) return -1;
    int p=nearestTile(x,y,-1);
    if (p<0) return -1;
    int i=population++;
    units[i]=(Unit){.at=p,.dest=p,.x=mapX(p),.y=mapY(p),.role=role,.red=red};
    units[i].hp=maxHp(&units[i]);
    job[i]=(Job){0};
    dispatch.meat[i]=0;
    otherSelected[i]=false;
    return i;
}

void cancelAction(void) {
    aiming=false;
    menu=false; placing=0; focus=-1; hint=NULL; notice=0; landDirty=true;
}

// Later in a match the two camps share a tight site budget. Reuse an
// exhausted resource or a ruin only once its last delivery has ended.
static int nextSite(void) {
    if (places<MAX_PLACES) return places;
    for (int p=RED_FORUM+1;p<places;p++) if (!place[p].hp) {
        bool used=false;
        for (int i=0;i<population;i++) {
            if (((job[i].task!=IDLE || job[i].carry) && job[i].site==p) ||
                (job[i].task==DROP && job[i].drop==p)) { used=true; break; }
        }
        if (!used) return p;
    }
    return -1;
}

bool spaceForSite(void) { return nextSite()>=0; }

int addPlace(int kind,int x,int y,int amount,int work) {
    int id=nextSite();
    if (id<0) return -1;
    if (id==places) places++;
    else {
        for (int p=0;p<places;p++) if (dispatch.flag[p].site==id+1) dispatch.flag[p].site=0;
        for (int i=0;i<population;i++) if (units[i].objective==id+1) units[i].objective=0;
        if (focus==id) { focus=-1; aiming=false; }
        otherDestroyed(id);
        dispatch.flag[id]=(Rally){0};
    }
    place[id]=(Place){.kind=kind,.x=x,.y=y,.left=amount,.work=work,.hp=durability[kind]};
    place[id].hp=hpLimit(&place[id]);
    return id;
}

void startVillage(bool battle) {
    duel=guestView=localGuest=otherAxes=false;
    otherArchitecture=otherWheel=0;
    memset(otherSelected,0,sizeof otherSelected);
    fixedWorld();
    resetWorld();
    villageGrid(false); villageGrid(true);
    village=true; population=0; housing=5; training=deposits=places=0;
    realm=(Realm){0}; menuPage=0; tapped=-1;
    game=(Match){.battle=battle,.raid=4500};
    stock[0]=stock[1]=stock[3]=200; stock[2]=0;
    memset(job,0,sizeof job);
    memset(&dispatch,0,sizeof dispatch);
    lastDelivery=-1;
    memset(place,0,sizeof place);
    addPlace(FORUM,400+ORIGIN_X,235+ORIGIN_Y,0,0);
    addPlace(BERRIES,440+ORIGIN_X,205+ORIGIN_Y,150,0);
    addPlace(TREE,340+ORIGIN_X,205+ORIGIN_Y,100,0);
    addPlace(GOLDMINE,340+ORIGIN_X,285+ORIGIN_Y,250,0);
    addPlace(QUARRY,440+ORIGIN_X,285+ORIGIN_Y,350,0);
    if (battle) {
        addPlace(FORUM,620+ORIGIN_X,235+ORIGIN_Y,0,0);
        place[RED_FORUM].red=true;
        setObstacle(place[RED_FORUM].x,place[RED_FORUM].y,true);
    }
    setObstacle(place[0].x,place[0].y,true);
    // Groves on both sides of the river let players expand beyond the starting clearing.
    static const int sites[][3]={
        {BERRIES,260,215},{BERRIES,310,175},{BERRIES,360,135},{BERRIES,290,295},
        {BERRIES,422,198},{BERRIES,442,183},
        {BERRIES,420,325},{TREE,290,195},{TREE,255,255},{TREE,325,145},
        {TREE,385,125},{TREE,260,275},{TREE,395,335},{TREE,465,320},
        {TREE,570,200},{TREE,630,290},{BERRIES,665,260},{BERRIES,560,275},
        {GOLDMINE,370,350},{QUARRY,580,130}
    };
    for (unsigned n=0;n<sizeof sites/sizeof sites[0];n++) {
        int kind=sites[n][0];
        addPlace(kind,sites[n][1]+ORIGIN_X,sites[n][2]+ORIGIN_Y,kind==TREE?100:kind==BERRIES?150:250,0);
    }
    addFrontier();
    cameraX=300+ORIGIN_X; cameraY=139+ORIGIN_Y;
    for (int i=0;i<3;i++) spawn(370+ORIGIN_X+i*20,260+ORIGIN_Y,VILLAGER,false);
    setupCombat();
    cancelAction();
}

void leaveTasks(void) {
    for (int i=0;i<population;i++) if (units[i].selected) {
        job[i].task=IDLE;
        units[i].assault=false;
        units[i].objective=0;
    }
}

void stopGroup(void) {
    cancelAction(); leaveTasks();
    for (int i=0;i<population;i++) if (units[i].selected) {
        Unit *u=units+i;
        u->pending=false;
        if (u->step && u->left) {
            u->dest=u->path[0]=u->path[u->left-1];
            u->left=1;
        } else {
            u->left=0; u->dest=u->at;
        }
    }
    markerTicks=0;
    orders++;
    message("HALTE   ORDRES ANNULES");
}

static void arriveNear(int i,int p) {
    Place *q=place+p;
    int dest=nearestTile(q->x+(i%3-1)*10,q->y+10,i);
    if (dest>=0) routeUnit(i,dest);
}

static int resource(int p) { return place[p].kind==FARM || place[p].kind==GAZELLE?BERRIES:place[p].kind; }

static bool accepts(int p,int i) {
    Place *q=place+p;
    if (q->work || !q->hp || q->red!=units[i].red) return false;
    if (q->kind==FORUM) return true;
    return q->kind==(job[i].kind==BERRIES && !dispatch.meat[i]?GRANARY:PIT);
}

static void deliverTo(int i,int p) {
    job[i].task=DROP;
    job[i].drop=p;
    units[i].assault=false;
    units[i].objective=0;
    arriveNear(i,p);
}

void returnCargo(int i) {
    Unit *u=units+i; Job *j=job+i;
    if (!j->carry) return;
    int first=-1,n=0;
    for (int p=0;p<places;p++) if (accepts(p,i)) { first=p; n++; }
    if (!n) { j->task=IDLE; return; }
    if (n==1) { deliverTo(i,first); return; }
    // Compare the actual approaches, not a straight line through the river.
    int best=CELLS,chosen=-1;
    for (int p=0;p<places;p++) if (accepts(p,i)) {
        int dest=nearestTile(place[p].x+(i%3-1)*10,place[p].y+10,i);
        int d=walkDistance(u->at,dest,best);
        if (d<best || (d==best && d<CELLS && place[p].kind!=FORUM)) {
            best=d; chosen=p;
        }
    }
    if (chosen<0) { j->task=IDLE; return; }
    deliverTo(i,chosen);
}

void assignWorker(int i,int p) {
    Job *j=job+i;
    units[i].assault=false;
    units[i].objective=0;
    j->site=p; j->timer=0;
    if (place[p].work) j->task=BUILD;
    else if (!goods(&place[p])) j->task=REPAIR;
    else {
        if (j->carry>=10 || (j->carry && (j->kind!=resource(p) ||
            dispatch.meat[i]!=(place[p].kind==GAZELLE)))) { returnCargo(i); return; }
        j->task=HARVEST; j->kind=resource(p);
    }
    arriveNear(i,p);
}

static void assign(int p) {
    orders++;
    for (int i=0;i<population;i++) if (units[i].selected && !units[i].role) assignWorker(i,p);
    Place *q=place+p;
    acknowledge(q->work || !goods(q)?BUILD_UNIT:q->kind==GAZELLE?HUNT_UNIT:q->kind==TREE?GATHER_WOOD:
                resource(p)==BERRIES?GATHER_FOOD:GATHER_ORE);
}

static bool built(int kind) {
    for (int i=0;i<places;i++) {
        Place *q=place+i;
        if (q->kind==kind && q->hp && !q->work && !q->red) return true;
    }
    return false;
}

static bool trainer(int p) {
    return p>=0 && p<places && !place[p].red && place[p].hp && !place[p].work && recruitRole(place+p)>=0;
}

void cancelRecruit(void) {
    if (!trainer(focus)) return;
    Place *q=place+focus;
    if (!q->queue) { message("FILE VIDE"); return; }
    int role=recruitRole(q);
    stock[0]+=foodCost[role];
    stock[1]+=woodCost[role];
    stock[2]+=goldCost[role];
    if (!--q->queue) q->timer=0;
    landDirty=true;
    message("DERNIERE FORMATION ANNULEE  COUT RENDU");
}

int rallyCell(int p) {
    if (!trainer(p)) return -1;
    Rally r=dispatch.flag[p];
    return r.tile-1;
}

void rallyMode(void) {
    if (!trainer(focus)) return;
    aiming=!aiming;
    hint=NULL; landDirty=true;
}

static void setFlag(int x,int y) {
    if (!trainer(focus)) { cancelAction(); return; }
    int target=-1;
    for (int p=0;p<places;p++) {
        Place *q=place+p;
        if (!q->hp || visibility(q->x,q->y)<2 || abs(q->x-x)>(q->kind==FORUM?22:16) ||
            y>q->y+5 || y<q->y-(q->kind==FORUM || q->kind==TREE?30:20)) continue;
        if (p==focus) {
            dispatch.flag[focus]=(Rally){0};
            aiming=false; landDirty=true;
            message("POINT DE RALLIEMENT RETIRE");
            return;
        }
        if (focus==0 && !q->red && (q->work || (goods(q) && q->left))) target=p;
        else if (focus!=0 && q->red && !goods(q)) target=p;
        if (target>=0) { x=q->x; y=q->y; break; }
    }
    int cell=nearestTile(x,y,-1);
    if (cell<0 || (target<0 && abs(mapX(cell)-x)+2*abs(mapY(cell)-y)>35)) {
        message("CHOISISSEZ UNE CASE ACCESSIBLE"); return;
    }
    dispatch.flag[focus]=(Rally){cell+1,target+1};
    markerX=mapX(cell); markerY=mapY(cell); markerTicks=25;
    aiming=false; landDirty=true;
    message(target<0?"RALLIEMENT  MARCHE":focus==0?"RALLIEMENT  TRAVAIL AUTOMATIQUE":"RALLIEMENT  ASSAUT");
}

static void nextResource(int i);
static void dispatchRecruit(int i,int p) {
    Rally r=dispatch.flag[p];
    if (!r.tile) return;
    if (r.site && r.site<=places) {
        int t=r.site-1;
        Place *q=place+t;
        if (!units[i].role && !q->red && (goods(q) || q->work)) {
            if (q->hp && (q->work || q->left)) { assignWorker(i,t); return; }
            if (goods(q)) {
                job[i].site=t; job[i].kind=resource(t); nextResource(i);
                if (job[i].task!=IDLE) return;
            }
        }
        if (units[i].role && q->red && q->hp && !goods(q)) { march(i,t); return; }
    }
    int dest=nearestTile(mapX(r.tile-1),mapY(r.tile-1),i);
    if (dest>=0) routeUnit(i,dest);
}

static void recruit(int p) {
    Place *q=&place[p];
    int type=q->kind;
    int waiting=0;
    for (int i=0;i<places;i++) if (!place[i].red) waiting+=place[i].queue;
    int role=recruitRole(q);
    if (role<0) return;
    int f=foodCost[role],wood=woodCost[role],gold=goldCost[role];
    if (q->work || q->red || !q->hp) return;
    if (((type==FORUM || type==ACADEMY || type==STABLE) && game.tools) || (type==BARRACKS && game.axes)) message("RECHERCHE EN COURS");
    else if (countSide(false)+waiting>=housing || countSide(false)+waiting>=50) message("CONSTRUISEZ UNE HABITATION");
    else if (q->queue>=5) message("FILE DE FORMATION PLEINE");
    else if (stock[0]<f || stock[1]<wood || stock[2]<gold) message("RESSOURCES INSUFFISANTES");
    else {
        stock[0]-=f; stock[1]-=wood; stock[2]-=gold;
        if (!q->queue++) q->timer=trainTime(type);
        landDirty=true;
        message("FORMATION EN COURS");
    }
}

void villageAction(void) {
    if (focus>=0 && recruitRole(&place[focus])>=0) recruit(focus);
    else if (selectionCount()) recenter();
    else cameraTo(place[0].x,place[0].y);
}

static void advanceAge(void) {
    if (realm.age==IRON) { message("AGE DU FER ATTEINT"); return; }
    if (game.tools) { message("RECHERCHE EN COURS"); return; }
    for (int p=0;p<places;p++) if (!place[p].red && place[p].queue &&
        (p==0 || place[p].kind==STABLE || place[p].kind==ACADEMY)) {
        message("ATTENDEZ LA FIN DES FORMATIONS"); return;
    }
    if (realm.age==STONE && built(BARRACKS)+built(GRANARY)+built(PIT)<2) {
        message("BATISSEZ 2 TYPES  GRENIER PUITS CASERNE"); return;
    }
    if (realm.age==TOOL && built(MARKET)+built(RANGE)+built(STABLE)<2) {
        message("BATISSEZ 2 TYPES  MARCHE ARCHERIE ECURIE"); return;
    }
    if (realm.age==BRONZE && !(built(ACADEMY) && built(GOVERNMENT))) {
        message("IL FAUT ACADEMIE ET GOUVERNEMENT"); return;
    }
    int food=ageFood[realm.age+1],gold=ageGold[realm.age+1];
    if (stock[0]<food || stock[2]<gold) {
        message(gold?"IL FAUT 1000 NOURR. ET 800 OR":realm.age==TOOL?"IL FAUT 800 NOURR.":"IL FAUT 500 NOURR.");
        return;
    }
    stock[0]-=food; stock[2]-=gold;
    game.tools=TOOL_TIME+realm.age*300;
    message("PASSAGE AU PROCHAIN AGE");
}

bool idleWorker(int i) {
    const Unit *u=units+i;
    return !u->red && u->role==VILLAGER && job[i].task==IDLE && !u->assault &&
           !u->pending && !u->left && !u->strike && u->hp>0;
}

void specialAction(void) {
    if (focus>=0 && place[focus].work) return;
    if (focus==0) {
        advanceAge();
    } else if (focus>=0 && place[focus].kind==MARKET && !place[focus].red) {
        if (realm.age<BRONZE) { message("AGE DU BRONZE REQUIS"); return; }
        if (realm.wheel) { message("ROUE DEJA RECHERCHEE"); return; }
        if (stock[0]<175 || stock[1]<75) { message("ROUE  175 NOURR. 75 BOIS"); return; }
        stock[0]-=175; stock[1]-=75; realm.wheel=600;
        message("RECHERCHE DE LA ROUE");
    } else if (focus>=0 && place[focus].kind==GOVERNMENT && !place[focus].red) {
        if (realm.architecture) { message("ARCHITECTURE DEJA RECHERCHEE"); return; }
        if (stock[0]<150 || stock[1]<175) { message("ARCHITECTURE  150 NOURR. 175 BOIS"); return; }
        stock[0]-=150; stock[1]-=175; realm.architecture=600;
        message("RECHERCHE DE L ARCHITECTURE");
    } else if (focus>=0 && place[focus].kind==BARRACKS && !place[focus].red) {
        if (!game.toolAge) { message("AGE DE L OUTIL REQUIS"); return; }
        if (game.axemen || game.axes || place[focus].queue || place[focus].work) return;
        if (stock[0]<100) { message("IL FAUT 100 DE NOURRITURE"); return; }
        stock[0]-=100; game.axes=AXE_TIME;
        message("RECHERCHE DES GUERRIERS A LA HACHE");
    } else if (game.battle && countClass(true,true)) {
        if (!visibility(place[RED_FORUM].x,place[RED_FORUM].y)) message("EXPLOREZ POUR TROUVER LE FORUM ENNEMI");
        else commandAttack(RED_FORUM);
    } else {
        int i=0;
        if (selectionCount()==1) {
            while (i<population && !units[i].selected) i++;
            i++;
        }
        for (int n=0;n<population;n++,i++) {
            if (i>=population) i=0;
            if (!idleWorker(i)) continue;
            cancelAction(); selectGroup(-1); units[i].selected=true; recenter(); acknowledge(PICK_UNIT); return;
        }
        message("AUCUN VILLAGEOIS INACTIF");
    }
}

static const char *requirement(int kind) {
    if (kind<HOUSE || kind>=KINDS || kind==GAZELLE || kind==SITE) return "BATIMENT INDISPONIBLE";
    if (kind>=RANGE && realm.age<TOOL) return "AGE DE L OUTIL REQUIS  R AU FORUM";
    if ((kind==ACADEMY || kind==GOVERNMENT) && realm.age<BRONZE) return "AGE DU BRONZE REQUIS";
    if ((kind==RANGE || kind==STABLE) && !built(BARRACKS)) return "CONSTRUISEZ UNE CASERNE";
    if ((kind==MARKET || kind==TOWER) && !built(GRANARY)) return "CONSTRUISEZ UN GRENIER";
    if ((kind==FARM || kind==GOVERNMENT) && !built(MARKET)) return "CONSTRUISEZ UN MARCHE";
    if (kind==ACADEMY && !built(STABLE)) return "CONSTRUISEZ UNE ECURIE";
    return NULL;
}

bool unlocked(int kind) { return !requirement(kind); }

void chooseBuilding(int kind) {
    menu=false; placing=0; landDirty=true;
    if (!countClass(false,true)) { message("SELECTIONNEZ UN VILLAGEOIS"); return; }
    const char *reason=requirement(kind);
    if (reason) { message(reason); return; }
    if (stock[1]<woodPrice(kind)) { message("BOIS INSUFFISANT"); return; }
    if (stock[3]<stonePrice(kind)) { message("PIERRE INSUFFISANTE"); return; }
    if (!spaceForSite()) { message("LIMITE DE BATIMENTS"); return; }
    placing=kind;
}

int buildCell(int x,int y) { return siteCell(x,y,false); }

int siteCell(int x,int y,bool red) {
    if (!red && visibility(x,y)<2) return -1;
    int cell=nearestTile(x,y,-1);
    if (cell<0 || abs(mapX(cell)-x)+2*abs(mapY(cell)-y)>11) return -1;
    x=mapX(cell); y=mapY(cell);
    for (int k=0;k<places;k++) {
        if (place[k].hp && abs(x-place[k].x)+2*abs(y-place[k].y)<43) return -2;
    }
    return cell;
}

static void construct(int x,int y) {
    if (!spaceForSite()) { cancelAction(); message("LIMITE DE BATIMENTS"); return; }
    if (!countClass(false,true)) { cancelAction(); message("SELECTIONNEZ UN VILLAGEOIS"); return; }
    if (!unlocked(placing)) { cancelAction(); message("BATIMENT REQUIS DETRUIT"); return; }
    if (stock[1]<woodPrice(placing) || stock[3]<stonePrice(placing)) {
        cancelAction(); message("RESSOURCES INSUFFISANTES"); return;
    }
    int cell=buildCell(x,y);
    if (cell<0) {
        message(cell==-2?"TROP PRES DU SITE VOISIN":"CASE OCCUPEE OU INACCESSIBLE"); return;
    }
    x=mapX(cell); y=mapY(cell);
    if (placing!=FARM && !setObstacle(x,y,true)) { message("PASSAGE A LAISSER LIBRE"); return; }
    stock[1]-=woodPrice(placing);
    stock[3]-=stonePrice(placing);
    playEffect(START_BUILD,x,y);
    int p=addPlace(placing,x,y,placing==FARM?farmYield(realm.age):0,
                   placing==HOUSE?480:placing==FARM?360:900);
    assign(p); cancelAction();
}

void villageTap(int x,int y,bool order) {
    if (aiming || (order && trainer(focus))) { setFlag(cameraX+x,cameraY+y); return; }
    if (order && (menu || placing)) { cancelAction(); return; }
    if (menu) {
        if (menuPage && y>=33 && y<60 && x>=128 && x<244) {
            menuPage=0; landDirty=true; return;
        }
        if (y>=60 && y<156 && x>=12 && x<244) {
            int row=(y-60)/24;
            int k=(x>=128?4:0)+row;
            if (k==7) { menuPage=!menuPage; landDirty=true; return; }
            int kind=buildMenu[menuPage][k];
            if (kind>=0) chooseBuilding(kind);
            return;
        }
        cancelAction(); return;
    }
    int wx=cameraX+x,wy=cameraY+y;
    if (placing) { construct(wx,wy); return; }
    if (!order) {
        // A primary click never changes the jobs of the previous selection.
        // Units in front of a site take priority for selection only.
        int selected=-1,best=100;
        for (int i=0;i<population;i++) {
            Unit *u=units+i;
            if (u->red) continue;
            int dx=u->x-wx,dy=u->y-wy-6;
            int d=dx*dx+dy*dy;
            if (d<best) { best=d; selected=i; }
        }
        cancelAction();
        selectGroup(-1);
        if (selected>=0) {
            units[selected].selected=true;
            if (tapped==selected && game.time-tapTime<=13) {
                for (int i=0;i<population;i++) {
                    Unit *u=units+i;
                    u->selected=!u->red && u->role==units[selected].role &&
                        (unsigned)(u->x-cameraX)<256 && (unsigned)(u->y-cameraY)<192;
                }
                tapped=-1;
            } else { tapped=selected; tapTime=game.time; }
            acknowledge(PICK_UNIT);
            return;
        }
    } else if (!selectionCount()) {
        message("SELECTIONNEZ VOS UNITES OU LE FORUM");
        return;
    }
    tapped=-1;
    if (game.battle && targetEnemy(wx,wy)) return;
    for (int p=0;p<places;p++) {
        Place *q=place+p;
        if (!q->hp || q->red || !visibility(q->x,q->y) || abs(wx-q->x)>(p==0?22:16) || wy>q->y+4 ||
            wy<q->y-(p==0?30:q->kind==TREE?28:20)) continue;
        if (!order) { focus=p; return; }
        if (countClass(false,true) && (q->work || (goods(q) && q->left))) {
            assign(p); cancelAction(); return;
        }
        if ((q->kind==FORUM || q->kind==GRANARY || q->kind==PIT) && !q->work) {
            bool carrying=false,wrong=false;
            for (int i=0;i<population;i++) if (units[i].selected && job[i].carry) {
                if (!accepts(p,i)) { wrong=true; continue; }
                deliverTo(i,p); carrying=true;
            }
            if (carrying) { acknowledge(WALK_UNIT); message("LIVRAISON AU DEPOT CHOISI"); return; }
            if (wrong && q->hp==hpLimit(q)) {
                message(q->kind==GRANARY?"GRENIER  BAIES ET FERMES":"PUITS  CHASSE BOIS OR ET PIERRE");
                return;
            }
        }
        if (countClass(false,true) && !goods(q) && q->hp<hpLimit(q)) {
            assign(p); cancelAction(); message("REPARATION  1 BOIS POUR 3 PV"); return;
        }
        break;
    }
    if (!order) return;
    cancelAction();
    unsigned previous=orders;
    sendTo(wx,wy);
    if (orders!=previous) { leaveTasks(); acknowledge(WALK_UNIT); }
}

static void nextResource(int i) {
    Job *j=&job[i];
    int p=-1,best=210;
    for (int k=0;k<places;k++) {
        Place *q=&place[k];
        if ((q->kind==GAZELLE)!=(place[j->site].kind==GAZELLE)) continue;
        if (q->kind==FARM && q->red!=units[i].red) continue;
        if (!duel && units[i].red && q->x<WIDTH/2) continue;
        if (!units[i].red && !visibility(q->x,q->y)) continue;
        if (!q->hp || q->work || !q->left || !goods(q) || resource(k)!=j->kind) continue;
        int d=abs(q->x-place[j->site].x)+2*abs(q->y-place[j->site].y);
        if (d<best) { p=k; best=d; }
    }
    if (p<0) { j->task=IDLE; return; }
    j->site=p; j->task=HARVEST; arriveNear(i,p);
}

static void advanceCamp(void) {
    if (notice && --notice==0) hint=NULL;
    if (game.tools && --game.tools==0) {
        game.toolAge=true;
        realm.age++;
        landDirty=true;
        message(ageName[realm.age]);
    }
    if (realm.wheel>0 && !--realm.wheel) {
        realm.wheel=-1;
        message("ROUE  VILLAGEOIS PLUS RAPIDES");
    }
    if (realm.architecture>0 && !--realm.architecture) {
        realm.architecture=-1;
        for (int k=0;k<places;k++) if (place[k].hp && !place[k].red && !goods(place+k))
            place[k].hp+=durability[place[k].kind]/5;
        message("ARCHITECTURE  BATIMENTS RENFORCES");
        landDirty=true;
    }
    if (game.axes && --game.axes==0) {
        game.axemen=true;
        for (int i=0;i<population;i++) if (!units[i].red && units[i].role==CLUB) units[i].hp+=10;
        message("VOS GUERRIERS PORTENT DES HACHES");
    }
    for (int p=0;p<places;p++) {
        Place *q=place+p;
        if (q->red || !q->queue || !q->hp || countSide(false)>=housing) continue;
        if (q->timer%12==1) landDirty=true;
        if (--q->timer==0) {
            int role=recruitRole(q);
            int i=spawn(q->x,q->y+20,role,false);
            if (i<0) { q->timer=1; continue; }
            dispatchRecruit(i,p);
            if (--q->queue) q->timer=trainTime(q->kind);
            message(role?"RENFORT PRET  X POUR L ARMEE":"VILLAGEOIS PRET");
        }
    }
    training=place[0].timer;
}

void villageTick(void) {
    game.time++;
    if (atlas.type) moveHerd();
    advanceCamp();
    if (duel) {
        swapCamp();
        if (markerTicks) markerTicks--;
        advanceCamp();
        swapCamp();
    }
    for (int i=0;i<population;i++) {
        Job *j=job+i;
        if (units[i].left || units[i].pending || j->task==IDLE) continue;
        Place *q=place+j->site;
        if (j->task==REPAIR) {
            int *materials=units[i].red?realm.redStock:stock;
            if (!q->hp || q->hp>=hpLimit(q) || !materials[1]) {
                if (!units[i].red && !materials[1] && q->hp<hpLimit(q)) message("REPARATION  BOIS INSUFFISANT");
                j->task=IDLE;
                continue;
            }
            if (++j->timer>=20) {
                j->timer=0; materials[1]--;
                q->hp=clamp(q->hp+3,0,hpLimit(q));
                playEffect(HAMMER,q->x,q->y);
                landDirty=true;
                if (q->hp==hpLimit(q)) message("REPARATION TERMINEE");
            }
        } else if (j->task==BUILD) {
            if (!q->hp) { j->task=IDLE; continue; }
            if (q->work && game.time%6==0) landDirty=true;
            if (q->work && game.time%24==0) playEffect(HAMMER,q->x,q->y);
            if ((q->red?otherArchitecture:realm.architecture)==-1 && (game.time&1) && q->work>1) q->work--;
            if (q->work && --q->work==0) {
                if (!q->red) housing+=roomFor(q->kind);
                if (duel && q->red) otherHousing+=roomFor(q->kind);
                landDirty=true;
                if (!q->red) message("CONSTRUCTION TERMINEE");
            }
            if (!q->work) {
                j->task=IDLE;
                if (q->kind==FARM) assignWorker(i,j->site);
            }
        } else if (j->task==DROP) {
            if (!accepts(j->drop,i)) { returnCargo(i); continue; }
            if (units[i].red) { realm.redStock[j->kind-1]+=j->carry; realm.redDeposits++; }
            else { stock[j->kind-1]+=j->carry; deposits++; lastDelivery=place[j->drop].kind; }
            j->carry=0; dispatch.meat[i]=0;
            if (q->hp && q->left && goods(q)) {
                j->task=HARVEST; j->timer=0; j->kind=resource(j->site);
                arriveNear(i,j->site);
            } else if (goods(q)) nextResource(i);
            else j->task=IDLE;
        } else if (!q->left || !q->hp) {
            if (j->carry) returnCargo(i); else nextResource(i);
        } else if (q->kind==GAZELLE && q->hp>1) {
            if (abs(q->x-units[i].x)+2*abs(q->y-units[i].y)>68) arriveNear(i,j->site);
            else if (!j->timer) {
                huntShot(i,j->site);
                j->timer=34;
            } else j->timer--;
        } else if (q->kind==GAZELLE && abs(q->x-units[i].x)+2*abs(q->y-units[i].y)>45 && !j->timer) {
            arriveNear(i,j->site); j->timer=1;
        } else if (++j->timer>=(realm.conquest?25:45)) {
            j->timer=0; q->left--; j->carry++;
            dispatch.meat[i]=q->kind==GAZELLE;
            playEffect(j->kind==TREE?CHOP:j->kind==BERRIES?PICK_FRUIT:HAMMER,q->x,q->y);
            if (!q->left) { q->hp=0; landDirty=true; }
            if (j->carry>=10 || !q->left) returnCargo(i);
        }
    }
    if (atlas.type && !(game.time%6)) updateSight();
    if (realm.conquest && !duel) opponentTick();
    if (game.battle) battleTick();
}
