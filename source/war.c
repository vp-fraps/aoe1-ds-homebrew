#include "maps.h"
#include "village.h"
#include "effects.h"
#include <stdlib.h>
#include <string.h>

Effect effects[16];
static unsigned fxIndex;

static int distance(const Unit *u,int x,int y) {
    return abs(u->x-x)+2*abs(u->y-y);
}

int maxHp(const Unit *u) {
    static const int hp[ROLES]={25,40,35,60,150,120,120,150};
    return u->role==CLUB && (u->red?otherAxes:game.axemen)?50:hp[u->role];
}

int attackPower(const Unit *u) {
    static const int strength[ROLES]={3,3,3,3,8,17,20,10};
    return ((u->red?otherAxes:game.axemen) && u->role==CLUB)?5:strength[u->role];
}

int armourPoints(const Unit *u) {
    static const int armour[ROLES]={0,0,0,0,0,5,7,1};
    return armour[u->role];
}

void setupCombat(void) {
    memset(effects,0,sizeof effects);
    fxIndex=0;
    spawn(place[0].x+50,place[0].y+15,SCOUT,false);
    if (game.battle) spawn(place[RED_FORUM].x-50,place[RED_FORUM].y+15,SCOUT,true);
}

void march(int i,int p) {
    Place *q=&place[p];
    Unit *u=&units[i];
    int dest=nearestTile(q->x+(i%3-1)*10,q->y+10,i);
    if (dest>=0) routeUnit(i,dest);
    u->assault=true;
    u->objective=p+1;
}

void commandAttack(int p) {
    cancelAction();
    if (!place[p].hp) return;
    leaveTasks();
    orders++;
    int n=0;
    for (int i=0;i<population;i++) if (units[i].selected) {
        march(i,p); n++;
    }
    if (n) {
        acknowledge(ATTACK_UNIT);
        markerX=place[p].x; markerY=place[p].y; markerTicks=32;
        message(p==RED_FORUM?"A L ATTAQUE  CIBLE  FORUM ROUGE":"CIBLE  BATIMENT ENNEMI");
    }
}

bool targetEnemy(int wx,int wy) {
    for (int p=RED_FORUM;p<places;p++) {
        Place *q=place+p;
        if (!q->hp || !q->red || !visibility(q->x,q->y) || abs(wx-q->x)>21 || wy<q->y-27 || wy>q->y+5) continue;
        if (selectionCount()) commandAttack(p);
        else { cancelAction(); focus=p; }
        return true;
    }
    for (int t=0;t<population;t++) {
        Unit *e=&units[t];
        if (!e->red || visibility(e->x,e->y)<2 || distance(e,wx,wy+6)>19) continue;
        if (!selectionCount()) { message("UNITE ROUGE  SELECTIONNEZ VOS SOLDATS"); return true; }
        cancelAction(); leaveTasks();
        for (int i=0;i<population;i++) if (units[i].selected) {
            Unit *u=units+i;
            u->assault=true;
            u->objective=-2-t;
            int dest=nearestTile(e->x,e->y,i);
            if (dest>=0) routeUnit(i,dest);
        }
        acknowledge(ATTACK_UNIT);
        markerX=e->x; markerY=e->y; markerTicks=28; orders++;
        return true;
    }
    return false;
}

static void raid(void) {
    game.waves++;
    int n=clamp(1+game.waves,2,6);
    for (int k=0;k<n && countSide(true)<14;k++) {
        int i=spawn(610+ORIGIN_X+10*(k%3),250+ORIGIN_Y+k*3,game.waves>=3 && !k?BOW:CLUB,true);
        if (i>=0) march(i,0);
    }
    if (countSide(true)<=n && game.waves>1) spawn(590+ORIGIN_X,235+ORIGIN_Y,CLUB,true);
    game.raid=game.time+clamp(3000-game.waves*150,1800,3000);
    message("ALERTE  RAID ENNEMI A L EST");
}

static void flash(Unit *u,int x,int y) {
    bool missile=u->role==BOW;
    playEffect(u->role==BOW?(game.hits%2?ARROW:ARROW_ALT):SWORD,u->x,u->y);
    u->aimX=x; u->aimY=y;
    u->flip=x<u->x;
    u->strike=u->role==BOW?20:25;
    u->cooldown=missile?42:36;
    effects[fxIndex++%16]=(Effect){u->x,u->y-10,x,y-6,9,missile,u->red};
    game.hits++;
}

static void fight(int i) {
    Unit *u=units+i;
    if (u->hit) u->hit--;
    if (u->strike) u->strike--;
    if (u->cooldown) u->cooldown--;
    if (u->hp<=0) return;
    if ((game.time+i)%5) return;
    int reach=u->role==BOW?103:25;
    bool marching=u->pending || u->left;
    if (!u->assault && marching) return;
    if (!u->role && !u->assault && !u->hit) return;

    int target=-1, best=u->role==BOW?130:u->role?94:30;
    for (int t=0;t<population;t++) {
        Unit *e=&units[t];
        if (u->red==e->red || e->hp<=0) continue;
        int d=distance(u,e->x,e->y);
        if (d<best) { target=t; best=d; }
    }

    // Positive objectives are buildings. Negative values below -1 track a
    // specific unit through a chase, even when it leaves the initial tile.
    if (u->objective<=-2) {
        int chosen=-2-u->objective;
        if (chosen<population && units[chosen].hp>0 && units[chosen].red!=u->red) target=chosen;
    }
    int p=u->objective-1;
    if (target<0 && (p<0 || !place[p].hp)) {
        if (!marching) u->assault=false;
        return;
    }
    int x,y;
    bool melee=reach==25;
    if (target>=0) { x=units[target].x; y=units[target].y; }
    else { x=place[p].x; y=place[p].y; reach+=15; }
    bool approaching=target<0 && marching && melee &&
        distance(u,x,y)>21 && abs(mapX(u->dest)-x)+2*abs(mapY(u->dest)-y)<=reach;
    if (distance(u,x,y)>reach || approaching) {
        if (target>=0 && (!marching || distance(&units[target],mapX(u->dest),mapY(u->dest))>36)) {
            int dest=nearestTile(x,y,i);
            if (dest>=0) { routeUnit(i,dest); u->assault=true; }
        } else if (target<0 && !marching) march(i,p);
        return;
    }

    // Complete a step already in progress, then stop to strike.
    if (u->step) {
        u->path[0]=u->path[u->left-1];
        u->left=1; u->dest=u->path[0];
    } else { u->left=0; u->dest=u->at; }
    u->pending=false;
    if (u->cooldown) return;
    int dmg=attackPower(u);
    flash(u,x,y);
    if (target>=0) {
        Unit *e=&units[target];
        if ((u->role==CAVALRY || u->role==HEAVY) && (e->role==CLUB || e->role==BOW)) dmg+=5;
        e->hp-=clamp(dmg-armourPoints(e),1,99); e->hit=24;
        if (!e->role && !e->assault && job[target].task!=IDLE) job[target].task=IDLE;
    } else {
        Place *q=place+p;
        q->hp=clamp(q->hp-dmg,0,hpLimit(q));
        landDirty=true;
        if (!q->hp) {
            if (!goods(q)) setObstacle(q->x,q->y,false);
            if (!q->work) {
                if (!q->red) housing-=roomFor(q->kind);
                else if (duel) otherHousing-=roomFor(q->kind);
            }
            if (focus==p) { focus=-1; aiming=false; }
            otherDestroyed(p);
            q->queue=q->timer=0;
            if (p==0 || p==RED_FORUM) {
                game.state=p==0?LOSS:WIN;
                menu=false; placing=0;
            }
        }
    }
}

// A gazelle reserves a short escape across two dry tiles. The destination
// and remaining strides fit in the otherwise unused training timer.
void huntShot(int unit,int p) {
    Unit *u=units+unit;
    Place *q=place+p;
    playEffect(ARROW,u->x,u->y);
    effects[fxIndex++%16]=(Effect){u->x,u->y-9,q->x,q->y-4,9,true,false};
    u->strike=18; u->aimX=q->x; u->aimY=q->y;
    q->hp=clamp(q->hp-3,1,10);
    if (q->hp==1) {
        q->timer=0;
        for (int k=0;k<population;k++) if (job[k].site==p && job[k].task==HARVEST) job[k].timer=0;
    } else if (!q->timer) {
        int start=nearestTile(q->x,q->y,-1),best=-1,score=0;
        if (start<0) return;
        int offset[]={1,-1,N,-N};
        for (int k=0;k<4;k++) {
            int v=start+offset[k],to=v+offset[k];
            if (!passable(v) || !passable(to) || abs(start%N-to%N)>2) continue;
            int d=distance(u,mapX(to),mapY(to));
            if (d>score) { score=d; best=to; }
        }
        if (best>=0) q->timer=(best+1)*32+18;
    }
    landDirty=true;
}

void moveHerd(void) {
    for (int p=6;p<places;p++) {
        Place *q=place+p;
        if (q->kind!=GAZELLE || q->hp<=1) continue;
        if (q->timer) {
            int ticks=q->timer%32,cell=q->timer/32-1;
            if (ticks && passable(cell)) {
                q->x+=(mapX(cell)-q->x)/ticks;
                q->y+=(mapY(cell)-q->y)/ticks;
                q->timer=ticks==1?0:q->timer-1;
            } else q->timer=0;
        }
        if (abs(q->x-cameraX-128)<145 && abs(q->y-cameraY-96)<117 &&
            (q->timer || game.time%12==0) && visibility(q->x,q->y)==2) landDirty=true;
    }
}

static void towers(void) {
    if (realm.towerTime) { realm.towerTime--; return; }
    realm.towerTime=44;
    for (int p=0;p<places;p++) {
        Place *q=place+p;
        if (q->kind!=TOWER || !q->hp || q->work) continue;
        int target=-1,best=111;
        for (int i=0;i<population;i++) {
            Unit *u=units+i;
            if (u->hp<=0 || u->red==q->red) continue;
            int d=distance(u,q->x,q->y);
            if (d<best) { target=i; best=d; }
        }
        if (target<0) continue;
        Unit *e=units+target;
        e->hp-=3; e->hit=24;
        effects[fxIndex++%16]=(Effect){q->x,q->y-24,e->x,e->y-6,9,true,q->red};
        playEffect(ARROW,q->x,q->y);
        game.hits++;
    }
}

void battleTick(void) {
    if (!realm.conquest && game.time>=game.raid) raid();
    towers();
    for (int i=0;i<16;i++) if (effects[i].life) effects[i].life--;
    for (int i=0;i<population && game.state==PLAY;i++) fight(i);
    for (int i=population-1;i>=0;i--) if (units[i].hp<=0) {
        if (units[i].red) game.kills++;
        else game.lost++;
        // removeUnit moves the last living entry into the vacated slot.
        for (int k=0;k<population;k++) {
            if (units[k].objective==-2-i) units[k].objective=0;
            else if (units[k].objective==-2-(population-1)) units[k].objective=-2-i;
        }
        removeUnit(i);
        job[i]=job[population];
    }
}
