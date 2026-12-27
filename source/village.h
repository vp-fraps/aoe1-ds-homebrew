#pragma once
#include "sim.h"
enum { FORUM, BERRIES, TREE, GOLDMINE, QUARRY, HOUSE, GRANARY, PIT, SITE,
       BARRACKS, RANGE, MARKET, FARM, STABLE, ACADEMY, GOVERNMENT, TOWER, GAZELLE, KINDS };
enum { IDLE, HARVEST, DROP, BUILD, REPAIR };
enum { VILLAGER, CLUB, BOW, SCOUT, CAVALRY, HOPLITE, PHALANX, HEAVY, ROLES };
enum { STONE, TOOL, BRONZE, IRON };
enum { PLAY, TITLE, PAUSE, WIN, LOSS, MAP_OPTIONS, LOBBY, CINEMA };
enum { TRAIN_TIME=600, MAX_PLACES=88, RED_FORUM=5, TOOL_TIME=1200, AXE_TIME=600 };
typedef struct {
    int kind,x,y,left,work;
    int hp,queue,timer;
    bool red;
} Place;
typedef struct { int task,site,drop,kind,carry,timer; } Job;
// One-based indices leave a zero-filled record compatible with old saves.
typedef struct { uint16_t tile,site; } Rally;
typedef struct { Rally flag[MAX_PLACES]; uint8_t meat[COUNT]; } Dispatch;
extern Dispatch dispatch;
extern bool aiming;
extern int lastDelivery;
void rallyMode(void);
void cancelRecruit(void);
int rallyCell(int p);
typedef struct {
    int time,raid,waves,kills,lost,hits,tools,axes,state;
    bool battle,toolAge,axemen;
} Match;
typedef struct { int x,y,tx,ty,life; bool arrow,red; } Effect;
extern bool village,landDirty,menu;
extern int placing,places,housing,training,stock[4],deposits,focus;
extern Place place[MAX_PLACES];
extern Job job[COUNT];
extern Match game;
typedef struct {
    int age,wheel,architecture,conquest;
    int redStock[4],redAge,redDeposits,redUnits,redTimer;
    int redThink,towerTime;
} Realm;
extern Realm realm;
extern bool duel,guestView,localGuest,otherSelected[COUNT],otherAxes;
extern int otherWheel,otherArchitecture,otherHousing,tapped,tapTime;
extern unsigned notice;
void startDuel(bool guest);
void swapCamp(void);
void otherDestroyed(int p);
extern int menuPage;
extern const char *const ageName[4], *const roleName[ROLES];
extern const int ageFood[4],ageGold[4],foodCost[ROLES],woodCost[ROLES],goldCost[ROLES];
extern const int buildMenu[2][8];
int woodPrice(int kind);
int stonePrice(int kind);
bool unlocked(int kind);
int farmYield(int age);
bool spaceForSite(void);
static inline int roomFor(int kind) { return kind==HOUSE?4:0; }
int hpLimit(const Place *q);
int recruitRole(const Place *q);
int addPlace(int kind,int x,int y,int amount,int work);
void assignWorker(int i,int p);
void returnCargo(int i);
void startConquest(void);
void startBronze(void);
void opponentTick(void);
void addFrontier(void);
int siteAt(int kind,bool red);
extern Effect effects[16];
extern const char *hint;
extern const int price[KINDS],durability[KINDS];
extern const char *const siteName[KINDS];
void startVillage(bool battle);
void cancelAction(void);
void villageTick(void);
void villageTap(int x,int y,bool order);
void villageAction(void);
void specialAction(void);
void chooseBuilding(int kind);
void leaveTasks(void);
void stopGroup(void);
void message(const char *msg);
void chooseClass(bool soldiers);
int countSide(bool red);
int countClass(bool soldiers,bool selected);
int nearestTile(int x,int y,int skip);
int siteCell(int x,int y,bool red);
int buildCell(int x,int y);
int spawn(int x,int y,int role,bool red);
int maxHp(const Unit *u);
int attackPower(const Unit *u);
int armourPoints(const Unit *u);
bool idleWorker(int i);
void battleTick(void);
void huntShot(int unit,int p);
void moveHerd(void);
bool targetEnemy(int wx,int wy);
void march(int i,int p);
void commandAttack(int p);
void setupCombat(void);
void cameraTo(int x,int y);
static inline bool goods(const Place *q) {
    return (q->kind>=BERRIES && q->kind<=QUARRY) || q->kind==FARM || q->kind==GAZELLE;
}
static inline int trainTime(int kind) {
    return kind==BARRACKS?450:kind==STABLE?720:kind==ACADEMY?840:TRAIN_TIME;
}
