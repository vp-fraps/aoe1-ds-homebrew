// Both DS run an identical world in host order. Flip just for commands,
// training and display so the normal village rules serve either player.
#include "maps.h"
#include "village.h"
#include <string.h>

bool duel,guestView,localGuest,otherSelected[COUNT],otherAxes;
int otherWheel,otherArchitecture,otherHousing;
static struct {
    bool toolAge,menu,aiming;
    int tools,axes,training,focus,placing,page,tapped,tapTime,delivery;
    int x,y,markerX,markerY,markerTicks,lastGroup;
    const char *hint;
    unsigned notice;
} other;

void otherDestroyed(int p) {
    if (duel && other.focus==p) { other.focus=-1; other.aiming=false; }
}

static int swapForum(int p) { return p==0?RED_FORUM:p==RED_FORUM?0:p; }
static int swapOrder(int target) {
    return target==1?RED_FORUM+1:target==RED_FORUM+1?1:target;
}

#define EXCHANGE(a,b) do { __typeof__(a) tmp_=(a); (a)=(b); (b)=tmp_; } while (0)
void swapCamp(void) {
    guestView=!guestView;
    EXCHANGE(game.toolAge,other.toolAge); EXCHANGE(game.tools,other.tools);
    EXCHANGE(game.axes,other.axes); EXCHANGE(game.axemen,otherAxes);
    EXCHANGE(game.kills,game.lost);
    if (game.state==WIN || game.state==LOSS) game.state=game.state==WIN?LOSS:WIN;
    EXCHANGE(realm.age,realm.redAge); EXCHANGE(realm.wheel,otherWheel);
    EXCHANGE(realm.architecture,otherArchitecture);
    EXCHANGE(deposits,realm.redDeposits);
    for (int k=0;k<4;k++) EXCHANGE(stock[k],realm.redStock[k]);
    EXCHANGE(housing,otherHousing); EXCHANGE(training,other.training);
    EXCHANGE(focus,other.focus); EXCHANGE(placing,other.placing); EXCHANGE(aiming,other.aiming);
    EXCHANGE(menu,other.menu); EXCHANGE(menuPage,other.page);
    EXCHANGE(tapped,other.tapped); EXCHANGE(tapTime,other.tapTime);
    EXCHANGE(lastDelivery,other.delivery); EXCHANGE(hint,other.hint); EXCHANGE(notice,other.notice);
    EXCHANGE(cameraX,other.x); EXCHANGE(cameraY,other.y);
    EXCHANGE(markerX,other.markerX); EXCHANGE(markerY,other.markerY);
    EXCHANGE(markerTicks,other.markerTicks); EXCHANGE(lastGroup,other.lastGroup);
    EXCHANGE(place[0],place[RED_FORUM]); EXCHANGE(dispatch.flag[0],dispatch.flag[RED_FORUM]);
    for (int p=0;p<places;p++) {
        if (!goods(place+p) || place[p].kind==FARM) place[p].red=!place[p].red;
        dispatch.flag[p].site=swapOrder(dispatch.flag[p].site);
    }
    for (int i=0;i<population;i++) {
        Unit *u=units+i;
        u->red=!u->red;
        EXCHANGE(u->selected,otherSelected[i]);
        u->objective=swapOrder(u->objective);
        job[i].site=swapForum(job[i].site);
        job[i].drop=swapForum(job[i].drop);
    }
}
#undef EXCHANGE

void startDuel(bool guest) {
    newWorld(RIVERS,1997,true);
    duel=true; localGuest=guest;
    memset(&other,0,sizeof other);
    other.tapped=other.focus=other.delivery=other.lastGroup=-1;
    other.x=place[RED_FORUM].x-128; other.y=place[RED_FORUM].y-96;
    otherHousing=housing=8;
    other.toolAge=game.toolAge=true;
    realm.age=realm.redAge=BRONZE;
    game.raid=0;
    int initial[]={500,500,250,200};
    memcpy(stock,initial,sizeof stock);
    memcpy(realm.redStock,initial,sizeof stock);
    // Replace the computer's guard and build the same two starting groups.
    population=0;
    for (int side=0;side<2;side++) {
        Place *q=place+(side?RED_FORUM:0);
        int forward=side?-1:1;
        for (int k=-1;k<=1;k++) spawn(q->x+20*k,q->y+20,VILLAGER,side);
        for (int k=-1;k<=1;k++) spawn(q->x+forward*40,q->y+12*k,k?CAVALRY:BOW,side);
    }
    if (guest) swapCamp();
    cameraTo(place[0].x,place[0].y);
    message("DUEL   DETRUISEZ LE FORUM ROUGE");
}
