// A two-player lockstep link. Only controls cross the radio. A sliding
// window repeats unacknowledged input, without ever inventing a missing tap.
#include "radio.h"
#include "village.h"
#include <nds.h>
#include <string.h>
#ifndef RIVES_TEST_LINK
#include <dswifi9.h>
#endif

enum { GAME_ID=0x31445341, PAD_HISTORY=8, RING=16 };
typedef struct {
    uint32_t version,source,peer,end,received,checked,digest,leaving;
    Pad input[PAD_HISTORY];
} Packet;
_Static_assert(sizeof(Packet)==64,"Link packet layout");
int connection;
bool joining;
unsigned silence,linkTick;
static unsigned roomTime,peer,remoteEnd,confirmed;
static Packet outgoing;
static Pad remote[RING];
// Keep input edges while the link waits for acknowledgements. In particular
// L+touch must reach the other DS even if L is released during a stall.
static Pad waiting[RING], lastSample;
static unsigned pendingAt, pendingCount;

static void rememberPad(Pad input) {
    bool edge=lastSample.keys!=input.keys;
    bool moved=(input.keys&KEY_TOUCH) && (input.x!=lastSample.x || input.y!=lastSample.y);
    if (!edge && !moved) return;
    if (pendingCount) {
        unsigned back=(pendingAt+pendingCount-1)%RING;
        // Keep the first point and latest endpoint of a queued drag.
        if (moved && !edge && pendingCount>=2 &&
            waiting[(back+RING-1)%RING].keys==input.keys) {
            waiting[back]=lastSample=input;
            return;
        }
    }
    if (pendingCount==RING) return;
    waiting[(pendingAt+pendingCount++)%RING]=lastSample=input;
}

static Pad dequeuePad(Pad current) {
    if (!pendingCount) return current;
    Pad first=waiting[pendingAt];
    pendingAt=(pendingAt+1)%RING;
    pendingCount--;
    return first;
}
static bool initialized;
static unsigned remoteCheck,remoteDigest;

#ifdef RIVES_TEST_LINK
// Dedicated emulator test build only. A parent process forwards the same
// 64-byte datagrams between two independent melonDS sessions.
static volatile struct {
    uint32_t id,written,read;
    Packet tx,rx;
} cable;
static void sendPacket(void) { cable.tx=outgoing; cable.written++; }
static bool receive(Packet *p) {
    if (!cable.read) return false;
    *p=cable.rx; cable.read=0; return true;
}
#else
static volatile int aid;
static volatile unsigned head,tail;
static Packet inbox[4];

static void incoming(Wifi_MPPacketType type,int addr,int len) {
    unsigned next=(tail+1)&3;
    if (type!=(joining?WIFI_MPTYPE_CMD:WIFI_MPTYPE_REPLY) || len!=(int)sizeof(Packet) || next==head) return;
    Wifi_RxRawReadPacket(addr,len,&inbox[tail]);
    __asm__ volatile("":::"memory");
    tail=next;
}

static void fromGuest(Wifi_MPPacketType type,int id,int addr,int len) {
    if (id==aid) incoming(type,addr,len);
}

static bool receive(Packet *p) {
    if (head==tail) return false;
    __asm__ volatile("":::"memory");
    *p=inbox[head];
    __asm__ volatile("":::"memory");
    head=(head+1)&3;
    return true;
}
static void sendPacket(void) {
    if (joining) Wifi_MultiplayerClientReplyTxFrame(&outgoing,sizeof outgoing);
    else if (aid>0) Wifi_MultiplayerHostCmdTxFrame(&outgoing,sizeof outgoing);
}

static void search(void) {
    if (connection==RADIO_START && Wifi_LibraryModeReady()) {
        if (joining) {
            Wifi_MultiplayerFromHostSetPacketHandler(incoming);
            Wifi_ScanMode();
        } else {
            static const char name[DSWIFI_BEACON_NAME_SIZE]={'A',0,'o',0,'E',0,'1',0,'D',0,'S'};
            Wifi_MultiplayerFromClientSetPacketHandler(fromGuest);
            Wifi_MultiplayerHostName(name,5);
            Wifi_SetChannel(6);
            Wifi_MultiplayerAllowNewClients(true);
            if (Wifi_BeaconStart("AoE1DS",GAME_ID)<0) { connection=NO_RADIO; return; }
        }
        connection=FINDING;
    }
    if (connection==FINDING && !(roomTime%5)) {
        if (joining) {
            int count=Wifi_GetNumAP();
            for (int i=0;i<count;i++) {
                Wifi_AccessPoint ap;
                if (Wifi_GetAPData(i,&ap)!=WIFI_RETURN_OK || !(ap.flags&WFLAG_APDATA_NINTENDO_TAG) ||
                    ap.nintendo.game_id!=GAME_ID || !ap.nintendo.allows_connections || !ap.rssi) continue;
                if (!Wifi_ConnectOpenAP(&ap)) connection=CONNECTING;
                break;
            }
        } else {
            unsigned mask=Wifi_MultiplayerGetClientMask();
            for (int i=1;i<=15;i++) if (mask&(1u<<i)) {
                aid=i;
                Wifi_MultiplayerAllowNewClients(false);
                connection=PAIRING;
                break;
            }
        }
    }
    if (connection==CONNECTING) {
        int state=Wifi_AssocStatus();
        if (state==ASSOCSTATUS_ASSOCIATED) connection=PAIRING;
        else if (state==ASSOCSTATUS_CANNOTCONNECT) { Wifi_ScanMode(); connection=FINDING; }
    }
}
#endif

void radioStart(bool client,unsigned nonce) {
    joining=client;
    pendingAt=pendingCount=0; lastSample=(Pad){0};
    silence=roomTime=peer=remoteEnd=linkTick=confirmed=remoteCheck=remoteDigest=0;
    outgoing=(Packet){.version=GAME_ID,.source=nonce?nonce:1};
    connection=RADIO_START;
#ifdef RIVES_TEST_LINK
    cable.written=cable.read=0;
    cable.id=0x514c4452;
    initialized=true;
    connection=PAIRING;
#else
    head=tail=aid=0;
    initialized=Wifi_InitDefault(INIT_ONLY|WIFI_LOCAL_ONLY);
    if (!initialized || (client?Wifi_MultiplayerClientMode(sizeof(Packet)):
        Wifi_MultiplayerHostMode(1,sizeof(Packet),sizeof(Packet)))<0) connection=NO_RADIO;
#endif
}

void radioClose(void) {
    if (initialized) {
        if (connection==LINKED) {
            outgoing.leaving=1;
            for (int k=0;k<3;k++) { sendPacket(); swiWaitForVBlank(); }
        }
#ifndef RIVES_TEST_LINK
        Wifi_MultiplayerFromClientSetPacketHandler(NULL);
        Wifi_MultiplayerFromHostSetPacketHandler(NULL);
        if (joining) Wifi_DisconnectAP();
        Wifi_IdleMode();
        swiWaitForVBlank(); swiWaitForVBlank();
        Wifi_DisableWifi();
        swiWaitForVBlank(); swiWaitForVBlank(); swiWaitForVBlank();
        Wifi_Deinit();
#endif
    }
    initialized=false;
    connection=ROOM;
}

static void compare(void) {
    if (remoteCheck && remoteCheck==outgoing.checked && remoteDigest!=outgoing.digest)
        connection=OUT_OF_SYNC;
}

void radioPoll(Pad input) {
    if (connection==ROOM || connection>LINKED) return;
    roomTime++;
#ifndef RIVES_TEST_LINK
    if (connection<PAIRING) search();
#endif
    if (connection<PAIRING && roomTime>1800) connection=TIMEOUT;
    if (connection!=PAIRING && connection!=LINKED) return;
    Packet p;
    while (receive(&p)) {
        if (p.version!=GAME_ID || !p.source || (peer && peer!=p.source) ||
            (p.peer && p.peer!=outgoing.source) || p.received>outgoing.end ||
            p.end>linkTick+RING || p.end>remoteEnd+PAD_HISTORY) continue;
        peer=outgoing.peer=p.source;
        if (!p.peer) continue;
        if (p.leaving) { connection=LEFT; return; }
        if (connection==PAIRING) connection=LINKED;
        if (p.received>confirmed) confirmed=p.received;
        while (remoteEnd<p.end) {
            remote[remoteEnd%RING]=p.input[remoteEnd%PAD_HISTORY];
            remoteEnd++;
        }
        if (p.checked>=remoteCheck) { remoteCheck=p.checked; remoteDigest=p.digest; compare(); }
        if (connection==OUT_OF_SYNC) return;
    }
    if (++silence>300) { connection=TIMEOUT; return; }
    if (connection==LINKED) rememberPad(input);
    if (connection==LINKED && outgoing.end<confirmed+PAD_HISTORY && outgoing.end<linkTick+4) {
        outgoing.input[outgoing.end%PAD_HISTORY]=dequeuePad(input);
        outgoing.end++;
    }
    outgoing.received=remoteEnd;
    sendPacket();
}

bool radioStep(Pad both[2]) {
    if (connection!=LINKED || linkTick>=remoteEnd || linkTick>=outgoing.end) return false;
    both[joining]=outgoing.input[linkTick%PAD_HISTORY];
    both[!joining]=remote[linkTick%RING];
    linkTick++;
    silence=0;
    return true;
}

// Check canonical state every two game seconds, independent of graphics,
// cameras and radio timing. Stop the match if the two histories disagree.
void radioCheck(void) {
    if (linkTick%60 && game.state==PLAY) return;
    uint32_t h=game.time;
    #define ADD(x) do { h=h*33u+(unsigned)(x); } while (0)
    ADD(game.state); ADD(population); ADD(places);
    ADD(realm.age); ADD(realm.redAge); ADD(housing); ADD(otherHousing);
    for (int k=0;k<4;k++) { ADD(stock[k]); ADD(realm.redStock[k]); }
    for (int k=0;k<places;k++) {
        Place *q=place+k;
        ADD(q->kind); ADD(q->x); ADD(q->y); ADD(q->hp); ADD(q->left);
        ADD(q->timer); ADD(q->work); ADD(q->queue); ADD(q->red);
        ADD(dispatch.flag[k].tile); ADD(dispatch.flag[k].site);
    }
    for (int k=0;k<population;k++) {
        Unit *u=units+k;
        ADD(u->red); ADD(u->at); ADD(u->dest); ADD(u->step); ADD(u->role); ADD(u->hp);
        ADD(u->objective); ADD(u->selected); ADD(otherSelected[k]); ADD(job[k].task);
        ADD(job[k].site); ADD(job[k].carry); ADD(job[k].timer);
    }
    #undef ADD
    outgoing.checked=linkTick;
    outgoing.digest=h;
    compare();
}
