#include "maps.h"
#include <nds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sim.h"
#include "village.h"
#include "art.h"
#include "save.h"
#include "effects.h"
#include "hud.h"
#include "radio.h"
#include "cinema.h"
#include <fat.h>
#include "objects_bin.h"
#include "village_bin.h"
#include "title_bin.h"
#define RED ARGB16(1,31,6,4)
#define BLUE ARGB16(1,6,17,31)
#include "panel_bin.h"
#include "letters_bin.h"
#include "palette_bin.h"
#include "troops_bin.h"

#define INK ARGB16(1,1,3,4)
#define LIGHT ARGB16(1,31,30,24)
#define MINT ARGB16(1,12,30,26)
#define GOLD ARGB16(1,31,23,9)

enum { FIGURES=18*8 };
static u16 *top,*terrain,*figures[FIGURES];
static u16 *visibleTop;
static bool topReady;
static u16 minimap[128*64] __attribute__((aligned(32)));
static struct { u8 start,end; } spans[KINDS+5][48];
static int eraArt(int kind,bool red) {
    if (!hasArt() || (red?realm.redAge:realm.age)<BRONZE) return kind;
    switch (kind) {
        case FORUM:return KINDS;
        case HOUSE:return KINDS+1;
        case BARRACKS:return KINDS+2;
        case GRANARY:return KINDS+3;
        case MARKET:return KINDS+4;
        default:return kind;
    }
}
static const u16 *iconFor(int kind) {
    return hasArt()?siteArt(kind):(const u16*)objects_bin+48*48*kind;
}
static const u16 *back;
static int mainBg,page;
static volatile uint32_t vblanks;
static unsigned frame, fps, missed, freeKiB, fpsMin=30, minFree=4096;
static bool pen,drag,overview;
// Deliberate short presses fire on release. Long holds are modifiers only.
enum { SHOULDER_WINDOW=14 };
static uint8_t armedL,armedR;
static bool rightTap;
static unsigned holdY,holdB;
static int x0,y0,px,py;
static int demo, demoTick;
static unsigned failed;
static int saveNotice;
// SELECT suspends the village in main RAM during the stress test.
static struct {
    Unit people[COUNT];
    int x,y,group,count,orders,steps,errors;
} saved;
static void countVBlank(void) { vblanks++; }

// Machine-readable snapshot shared with the test runner. No writes from host.
static volatile struct {
    uint32_t magic,version,frame,vblank,selected,moving,orders,errors,freeKiB,fps,missed;
    uint32_t cx,cy,steps,demo,visible,minFree,minFPS,dsMode,drag;
    uint16_t at[COUNT],dest[COUNT];
    uint32_t village,people,housing,training,stock[4],deposits,places,menu,placing,carry,localArt;
    uint32_t fieldCount,shared,individual;
    uint32_t state,battle,time,allies,soldiers,archers,enemies,home,rival,kills,lost,hits,waves,raid;
    uint32_t toolAge,tools,axes,upgraded,queued,built,barracksX,barracksY;
    uint32_t serial,snapshot,length,storage;
    uint32_t fx,played;
    uint32_t age,conquest,redFood,redWood,redUnits,redDeposits,redAge,wheel,architecture,redBuildings;
    uint32_t focusKind,selectedWorkers,selectedArmy;
    uint32_t ui,vox,spoken,lastVoice;
    uint32_t seed,type,visibleMap,explored,rivalVisible,mapX,mapY,redX,redY;
    uint32_t huntX,huntY,huntHP,overview;
    uint32_t aiming,flag,flagSite,lastDelivery,foodToGranary,autoWork;
    uint32_t duel,localGuest,connection,linkTick,silence;
    uint32_t movieFrame,movieDisplayed;
} stats;

static void intro(void);
static void movieCaption(unsigned index);
static inline int miniX(int x) {
    return village && atlas.type?x/10:(x-ORIGIN_X)*2/15;
}
static inline int miniY(int y) {
    return village && atlas.type?y/10:(y-ORIGIN_Y)*2/15;
}
static void renderMini(void) {
    bool wide=village && atlas.type;
    for (int y=0;y<64;y++) for (int x=0;x<128;x++) {
        int i=x+128*y;
        if (abs(x-64)+2*abs(y-32)>63) minimap[i]=INK;
        else {
            int r=0,g=0,b=0;
            for (int j=0;j<7;j+=2) {
                int start=wide?diamondIndex(x*10+1,y*10+1+j):
                    x*15/2+FIXED_WIDTH*(y*15/2+j);
                for (int k=0;k<7;k+=2) {
                    u16 c=ground[start+k];
                    r+=c&31; g+=(c>>5)&31; b+=(c>>10)&31;
                }
            }
            minimap[i]=ARGB16(1,r/16,g/16,b/16);
        }
    }
    DC_FlushRange(minimap,sizeof minimap);
}

static void updateTerrain(void) {
    static unsigned previous;
    static bool generated;
    bool random=village && atlas.type;
    if (previous==mapRevision && generated==random) return;
    if (generated || random) { refreshTerrain(random); renderMini(); }
    previous=mapRevision; generated=random;
    landDirty=true;
}

static void setup(void) {
    lcdMainOnBottom();
    videoSetMode(MODE_5_2D);
    videoSetModeSub(MODE_5_2D);
    vramSetBankA(VRAM_A_MAIN_BG);
    vramSetBankB(VRAM_B_MAIN_BG);
    vramSetBankC(VRAM_C_SUB_BG);
    vramSetBankD(VRAM_D_LCD);
    vramSetBankE(VRAM_E_MAIN_SPRITE);
    mainBg=bgInit(3,BgType_Bmp16,BgSize_B16_256x256,0,0);
    bgSetPriority(mainBg,3);
    terrain=bgGetGfxPtr(mainBg);
    visibleTop=bgGetGfxPtr(bgInitSub(3,BgType_Bmp16,BgSize_B16_256x256,0,0));
    top=VRAM_D;
    oamInit(&oamMain,SpriteMapping_1D_64,false);
    back=(const u16 *)panel_bin;
    dmaCopy(back,top,256*192*2);
    dmaCopy(palette_bin,SPRITE_PALETTE,40);
    irqSet(IRQ_VBLANK,countVBlank);
    irqEnable(IRQ_VBLANK);
    detectSaves(fatInitDefault());
    loadSkin();
    if (canSave) cinema(top,visibleTop,&vblanks,movieCaption);
    stats.state=TITLE;
    loadArt();
    if (!hasArt()) for (int i=0;i<FIGURES;i++) {
        figures[i]=oamAllocateGfx(&oamMain,SpriteSize_16x16,SpriteColorFormat_256Color);
        if (!figures[i]) abort();
        dmaCopy(troops_bin+256*i,figures[i],256);
    }
    initEffects();
    int iconWidth=hasArt()?64:48;
    for (int k=0;k<KINDS+(hasArt()?5:0);k++) for (int row=0;row<48;row++) {
        const u16 *p=iconFor(k)+row*iconWidth;
        int left=0,right=iconWidth;
        while (left<right && !p[left]) left++;
        while (right>left && !p[right-1]) right--;
        spans[k][row].start=left; spans[k][row].end=right;
    }
    renderMini();
    stats.localArt=hasArt();
    startVillage(false);
    game.state=TITLE;
    back=(const u16 *)village_bin;
    intro();
}

static void pixel(u16 *to,int x,int y,u16 c) {
    if ((unsigned)x<256 && (unsigned)y<192) to[256*y+x]=c;
}

static void rect(u16 *to,int a,int b,int x,int y,u16 c) {
    if (a>x) { int t=a; a=x; x=t; }
    if (b>y) { int t=b; b=y; y=t; }
    for (int i=a;i<=x;i++) { pixel(to,i,b,c); pixel(to,i,y,c); }
    for (int i=b;i<=y;i++) { pixel(to,a,i,c); pixel(to,x,i,c); }
}

static void writeText(u16 *to,int x,int y,const char *s,int scale,u16 c) {
    for (;*s;s++,x+=5*scale) {
        const u8 *rows=letters_bin+6*(*s-32);
        for (int j=0;j<6*scale;j++)
            for (int i=0;i<4*scale;i++)
                if (rows[j/scale] & (8>>(i/scale))) pixel(to,x+i,y+j,c);
    }
}

static void label(int x,int y,const char *s,int scale,int width,u16 c) {
    for (int j=0;j<6*scale;j++) {
        int p=256*(y+j)+x;
        for (int i=0;i<width;i++) top[p+i]=back[p+i];
    }
    writeText(top,x,y,s,scale,c);
}

static void number(int x,int y,unsigned n,int k,int w) {
    char text[12];
    snprintf(text,sizeof text,"%u",n);
    label(x,y,text,k,w,LIGHT);
}

static void fill(u16 *to,int a,int b,int x,int y,u16 c);
#define BROWN ARGB16(1,6,3,1)
#define IVORY ARGB16(1,31,28,21)

static void intro(void) {
    if (skin) paintPage(top,&skin->title);
    else dmaCopy(title_bin,top,256*192*2);
    topReady=true;
}

// Mirror the four stock icons in the order used at the top. Each figure is
// the number of people working on that resource, including the trip home.
static void economyBar(void) {
    int assigned[QUARRY+1]={0},freeWorkers=0,army=0;
    for (int i=0;i<population;i++) {
        if (units[i].red) continue;
        if (units[i].role!=VILLAGER) army++;
        else if (idleWorker(i)) freeWorkers++;
        else if (job[i].task==HARVEST || job[i].task==DROP) assigned[job[i].kind]++;
    }
    static const int order[]={TREE,BERRIES,GOLDMINE,QUARRY};
    char line[24];
    for (int k=0;k<4;k++) {
        int x=5+37*k;
        for (int y=0;y<13;y++) {
            const u16 *icon=skin->panel+256*(5+y)+4+k*64;
            for (int j=0;j<19;j++) top[256*(177+y)+x+j]=icon[j];
        }
        snprintf(line,sizeof line,"%d",assigned[order[k]]);
        writeText(top,x+21,181,line,1,IVORY);
    }
    snprintf(line,sizeof line,"LIBRES %d",freeWorkers);
    writeText(top,153,181,line,1,freeWorkers?GOLD:IVORY);
    snprintf(line,sizeof line,"ARMEE %d",army);
    writeText(top,211,181,line,1,IVORY);
}

static void classicInfo(const char *text,const char *detail,const char *msg) {
    int selected=-1,icon=FORUM,hp=place[0].hp,total=hpLimit(place);
    int own=countSide(false),soldiers=countClass(true,true);
    int group=selectionCount();
    char line[52];
    for (int i=0;i<population;i++) if (units[i].selected) { selected=i; break; }
    for (int k=0;k<4;k++) {
        int n=stock[k==0?1:k==1?0:k];
        snprintf(line,sizeof line,"%d",n);
        if (n>999 && n<=9999) {
            for (int i=0;i<4;i++) {
                char digit[]={line[i],0};
                writeText(top,64*k+26+i*9,6,digit,2,BROWN);
            }
        } else {
            int sz=n>9999?1:2;
            writeText(top,64*k+43-(int)strlen(line)*5*sz/2,sz==1?9:6,line,sz,BROWN);
        }
    }
    writeText(top,9,30,ageName[realm.age],1,IVORY);
    snprintf(line,sizeof line,"POP %d/%d",own,clamp(housing,0,50));
    writeText(top,104,30,line,1,IVORY);
    snprintf(line,sizeof line,"%02d:%02d",game.time/1800,game.time/30%60);
    writeText(top,220,30,line,1,GOLD);
    if (focus>=0) {
        Place *q=place+focus;
        icon=q->kind;
        hp=q->hp; total=hpLimit(q);
        if (goods(q) && !q->work) {
            hp=q->left; total=icon==GOLDMINE || icon==QUARRY || icon==FARM?250:150;
        } else if (q->work) {
            total=icon==HOUSE?480:icon==FARM?360:900;
            hp=total-q->work;
        } else if (q->queue) {
            total=trainTime(q->kind); hp=total-q->timer;
        }
    } else if (selected>=0) {
        Unit *u=units+selected;
        icon=KINDS+u->role;
        hp=total=0;
        for (int i=0;i<population;i++) if (units[i].selected) {
            hp+=units[i].hp; total+=maxHp(units+i);
        }
        if (group==1 && !u->role && (job[selected].task==HARVEST || job[selected].task==DROP)) {
            switch (place[job[selected].site].kind) {
                case FARM: text="FERMIER"; break;
                case GAZELLE: text="CHASSEUR"; break;
                case TREE: text="BUCHERON"; break;
                case BERRIES: text="CUEILLEUR"; break;
                default: text="MINEUR"; break;
            }
        }
    } else text="VOTRE VILLAGE";
    writeText(top,10,51,text,1,BROWN);
    hudIcon(top,9,64,icon,true);
    if (focus>=0 && goods(place+focus) && !place[focus].work)
        snprintf(line,sizeof line,"%d",place[focus].left);
    else if (focus>=0 && (place[focus].queue || place[focus].work))
        snprintf(line,sizeof line,"%d %%",total?100*hp/total:0);
    else snprintf(line,sizeof line,"%d/%d",hp,total);
    writeText(top,57,69,line,1,BROWN);
    fill(top,56,78,111,83,ARGB16(1,14,2,1));
    int amount=total?clamp(hp*54/total,0,54):0;
    if (amount) fill(top,57,79,56+amount,82,ARGB16(1,4,19,3));
    if (focus>=0 && place[focus].red) snprintf(line,sizeof line,"ENNEMI");
    else if (focus>=0 && place[focus].work) snprintf(line,sizeof line,"CHANTIER");
    else if (focus>=0 && goods(place+focus)) snprintf(line,sizeof line,"RESERVE");
    else if (focus>=0 && place[focus].queue) snprintf(line,sizeof line,"FORMATION");
    else if (group>1) snprintf(line,sizeof line,"GROUPE  %d",group);
    else if (selected>=0 && !units[selected].role) {
        const char *const work[]={"LIBRE","RECOLTE","TRANSPORT","CHANTIER","REPARATION"};
        const char *state=work[job[selected].task];
        if (job[selected].task==IDLE && !idleWorker(selected)) state=units[selected].assault?"ATTAQUE":"EN ROUTE";
        snprintf(line,sizeof line,"%s",state);
    } else snprintf(line,sizeof line,"ANTIQUITE");
    writeText(top,57,90,line,1,BROWN);
    if (selected>=0 && group==1 && units[selected].role) {
        snprintf(line,sizeof line,"ATTAQUE %d  ARMURE %d",attackPower(units+selected),armourPoints(units+selected));
        detail=line;
    } else if (selected>=0 && !units[selected].role && (job[selected].task==HARVEST || job[selected].carry)) {
        static const char *const kind[]={"CHARGE","NOURRITURE","BOIS","OR","PIERRE"};
        snprintf(line,sizeof line,"%s  %d/10",kind[job[selected].kind],job[selected].carry);
        detail=line;
    }
    if (group>1 && soldiers) {
        snprintf(line,sizeof line,"%d SOLDATS  %d CIVILS",soldiers,group-soldiers);
        detail=line;
    } else if (group>1) {
        int carried=0;
        for (int i=0;i<population;i++) if (units[i].selected) carried+=job[i].carry;
        snprintf(line,sizeof line,"CHARGE  %d/%d",carried,10*group);
        detail=line;
    }
    writeText(top,10,111,detail,1,BROWN);
    bool army=countClass(true,false)>0;
    bool assault=game.battle && army && soldiers;
    bool ready=focus>=0 && !place[focus].red && !place[focus].work;
    int role=ready?recruitRole(place+focus):-1;
    if (role>=0 && place[focus].queue) {
        const u16 *pic=skin->icons[KINDS+role].small;
        for (int k=0;k<place[focus].queue;k++) {
            int x=155+12*k;
            rect(top,x-1,27,x+10,38,k?IVORY:GOLD);
            for (int j=0;j<10;j++) for (int i=0;i<10;i++)
                top[(28+j)*256+x+i]=pic[40*j+2*i];
        }
    }
    int items[]={FORUM,KINDS+VILLAGER,KINDS+(army && !soldiers?CLUB:VILLAGER),FORUM};
    const char *keys[]={"A","R","X","Y"};
    if (role>=0) { items[0]=KINDS+role; items[3]=icon; keys[3]="L"; }
    else if (group>soldiers) { items[0]=KINDS+ROLES; keys[0]="L"; }
    else if (selected>=0) items[0]=KINDS+units[selected].role;
    if (ready && (icon==FORUM || icon==BARRACKS || icon==GOVERNMENT || icon==MARKET)) {
        items[1]=KINDS+ROLES+2;
        if ((icon==FORUM && realm.age==IRON) || (icon==BARRACKS && game.axemen) ||
            (icon==GOVERNMENT && realm.architecture) || (icon==MARKET && realm.wheel)) items[1]=-1;
    } else if (assault) items[1]=visibility(place[RED_FORUM].x,place[RED_FORUM].y)?KINDS+ROLES+1:-1;
    if (focus>=0 && place[focus].work) items[1]=-1;
    for (int i=0;i<4;i++) {
        if (items[i]<0) continue;
        int x=7+32*i;
        rect(top,x-1,130,x+20,151,GOLD);
        hudIcon(top,x,131,items[i],false);
        writeText(top,x+22,139,keys[i],1,IVORY);
    }
    if (atlas.type && !visibility(place[RED_FORUM].x,place[RED_FORUM].y)) {
        snprintf(line,sizeof line,"CARTE   %04u",atlas.seed);
        writeText(top,142,132,line,1,IVORY);
        writeText(top,142,144,"Y LONG  CARTE",1,GOLD);
    } else if (game.battle) {
        int sec=clamp(game.raid-game.time+29,0,100000)/30;
        snprintf(line,sizeof line,"BLEU %d   ROUGE %d",place[0].hp,place[RED_FORUM].hp);
        writeText(top,142,132,line,1,IVORY);
        if (duel) snprintf(line,sizeof line,"%s",silence>10?"ATTENTE AUTRE DS":localGuest?"DUEL   INVITE":"DUEL   HOTE");
        else snprintf(line,sizeof line,"RAID   %02d:%02d",sec/60,sec%60);
        writeText(top,142,144,line,1,GOLD);
    } else {
        writeText(top,142,132,"VILLAGE LIBRE",1,IVORY);
        writeText(top,142,144,"Y LONG  CARTE",1,GOLD);
    }
    writeText(top,8,163,msg,1,BROWN);
    economyBar();
}

static void drawVillage(void) {
    char text[64];
    if (!skin) for (int i=0;i<4;i++) number(9+62*i,15,stock[i],2,49);
    int own=countSide(false),soldiers=countClass(true,true);
    snprintf(text,sizeof text,"%d/%d",own,housing>50?50:housing);
    if (!skin) label(151,57,text,2,100,LIGHT);
    const char *msg="TAP CHOISIR   L+TAP ORDRE   R+PAD VITE";
    char detail[44]="";
    if (focus>=0) {
        Place *q=place+focus;
        snprintf(text,sizeof text,"%s",siteName[q->kind]);
        if (q->kind==GAZELLE) msg="VILLAGEOIS PUIS L + TAP SUR LA GAZELLE";
        if (goods(q)) snprintf(detail,sizeof detail,"RESTE  %d",q->left);
        else snprintf(detail,sizeof detail,"%d / %d PV",q->hp,hpLimit(q));
        if (q->work) {
            msg=q->red?"CHANTIER ROUGE   X  ARMEE":"CHANTIER  AJOUTEZ DES VILLAGEOIS";
            snprintf(detail,sizeof detail,"TRAVAUX  %d S",(q->work+29)/30);
        } else if (q->red) msg="BATIMENT ROUGE    X  ARMEE    R  ASSAUT";
        else if (focus==0) {
            static const char *const next[]={
                "A  VILLAGEOIS 50   R  OUTIL 500 N",
                "A  VILLAGEOIS 50   R  BRONZE 800 N",
                "A  VILLAGEOIS 50   R  FER 1000 N 800 OR",
                "A  VILLAGEOIS 50 NOURR."};
            msg=next[realm.age];
            if (game.tools) {
                msg=ageName[realm.age+1];
                snprintf(detail,sizeof detail,"PASSAGE  %d S",(game.tools+29)/30);
            }
        } else if (q->kind==BARRACKS) {
            msg=game.axemen?"A  HACHE  50 NOURR.":game.toolAge?
                "A  GUERRIER 50     R  HACHE 100":"A  GUERRIER A MASSUE  50 NOURR.";
            if (game.axes) snprintf(detail,sizeof detail,"HACHE  %d S",(game.axes+29)/30);
        } else if (q->kind==RANGE) msg="A  ARCHER  40 NOURR.  20 BOIS";
        else if (q->kind==STABLE) {
            msg=realm.age==TOOL?"A  ECLAIREUR  100 NOURR.":realm.age==BRONZE?
                "A  CAVALIER  70 NOURR.  80 OR":"A  CAVALIER LOURD  70 NOURR.  80 OR";
        } else if (q->kind==ACADEMY) {
            msg=realm.age==IRON?"A  PHALANGE  60 NOURR.  40 OR":"A  HOPLITE  60 NOURR.  40 OR";
        } else if (q->kind==MARKET) {
            msg=realm.wheel<0?"ROUE   VILLAGEOIS PLUS RAPIDES":realm.age<BRONZE?
                "FERMES DISPONIBLES   ROUE AU BRONZE":"R  ROUE  175 NOURR.  75 BOIS";
            if (realm.wheel>0) snprintf(detail,sizeof detail,"ROUE  %d S",(realm.wheel+29)/30);
        } else if (q->kind==GOVERNMENT) {
            msg=realm.architecture<0?"ARCHITECTURE   BATIMENTS RENFORCES":"R  ARCHITECTURE   150 NOURR.  175 BOIS";
            if (realm.architecture>0) snprintf(detail,sizeof detail,"TRAVAUX  %d S",(realm.architecture+29)/30);
        } else if (q->kind==TOWER) msg="TIR AUTOMATIQUE SUR LES ENNEMIS";
        else if (q->kind==GRANARY) msg="GRENIER   BAIES ET FERMES";
        else if (q->kind==PIT) msg="PUITS   CHASSE BOIS OR ET PIERRE";
        if (q->queue) {
            snprintf(detail,sizeof detail,"FILE %d/5   %d S",q->queue,(q->timer+29)/30);
            msg="A AJOUTER   L PUIS A ANNULER   L+TAP BUT";
        }
        else if (!q->work && !q->red && recruitRole(q)>=0 && !game.tools && !game.axes)
            snprintf(detail,sizeof detail,"L+TAP DRAPEAU %s",rallyCell(focus)>=0?"OUI":"");
        if (aiming) {
            msg="TOUCHEZ LA CIBLE OU CE BATIMENT POUR EFFACER";
            snprintf(detail,sizeof detail,"%s",q->queue?"A  ANNULER 1 RECRUE":"B  RETOUR");
        }
    } else {
        if (soldiers) {
            if (stats.selected>(unsigned)soldiers) snprintf(text,sizeof text,"%u UNITES",(unsigned)stats.selected);
            else snprintf(text,sizeof text,"%d SOLDAT%s",soldiers,soldiers>1?"S":"");
            msg=game.battle && visibility(place[RED_FORUM].x,place[RED_FORUM].y)?"L + TAP  ATTAQUER    R  ASSAUT DU FORUM":"L + TAP  DEPLACER    R + PAD  VITE";
        } else {
            if (stats.selected) snprintf(text,sizeof text,"%u VILLAGEOIS",(unsigned)stats.selected);
            else snprintf(text,sizeof text,"AUCUNE");
            if (stats.selected) msg=place[0].hp<hpLimit(place)?
                "L + TAP SUR LE FORUM  REPARER   L  BATIR":"L+TAP BOIS OU BAIES   L BATIR   R LIBRE";
        }
        if (stats.selected==1) {
            for (int i=0;i<population;i++) if (units[i].selected) {
                snprintf(text,sizeof text,"%s",units[i].role==CLUB && game.axemen?"GUERRIER A LA HACHE":roleName[units[i].role]);
            if (job[i].task==DROP) msg=place[job[i].drop].kind==GRANARY?"LIVRAISON AU GRENIER":
                place[job[i].drop].kind==PIT?"LIVRAISON AU PUITS":"LIVRAISON AU FORUM";
            if (job[i].carry) snprintf(detail,sizeof detail,"CHARGE %d   %d PV",job[i].carry,units[i].hp);
                else snprintf(detail,sizeof detail,"%d / %d PV",units[i].hp,maxHp(&units[i]));
            }
        } else snprintf(detail,sizeof detail,"ARMEE  %d",countClass(true,false));
    }
    if (skin) {
        if (menu) msg="CHOISISSEZ UN BATIMENT    B  ANNULER";
        if (placing) msg="TOUCHEZ UN EMPLACEMENT LIBRE";
        if (hint) msg=hint;
        if (overview) msg="TAP  CENTRER     L+TAP  ORDRE     B  RETOUR";
        classicInfo(text,detail,msg);
        return;
    }
    label(151,93,text,1,100,LIGHT);
    label(151,112,detail,1,100,MINT);
    label(52,41,ageName[realm.age],1,86,MINT);
    if (game.battle) {
        int sec=(game.raid-game.time+29)/30;
        if (duel) snprintf(text,sizeof text,"DUEL   NOUS %d   EUX %d    %s",
                 place[0].hp,place[RED_FORUM].hp,silence>10?"ATTENTE DS":"X ARMEE");
        else snprintf(text,sizeof text,"NOUS %d   EUX %d     RAID %d:%02d     X ARMEE",
                      place[0].hp,place[RED_FORUM].hp,sec/60,sec%60);
        label(9,143,text,1,238,sec<20?GOLD:MINT);
    } else label(9,143,"X  GROUPE   Y LONG CARTE   START PAUSE",1,238,MINT);
    if (menu) msg="CHOISISSEZ UN BATIMENT    B  ANNULER";
    if (placing) msg="TOUCHEZ UN EMPLACEMENT LIBRE";
    if (hint) msg=hint;
    if (overview) msg="TAP  CENTRER     L+TAP  ORDRE     B  RETOUR";
    label(10,182,msg,1,236,MINT);
}

static void quickHelp(void) {
    static const char *const rows[][2]={
        {"STYLET","CHOISIR OU TRACER UN CADRE"},
        {"DOUBLE TAP","MEME TYPE A L ECRAN"},
        {"L + STYLET","MARCHER  RECOLTER  ATTAQUER"},
        {"R + CROIX","DEFILEMENT RAPIDE   X4"},
        {"Y MAINTENU","CARTE  TOUCHER POUR CENTRER"},
        {"L BREF","CONSTRUIRE OU RALLIER"},
        {"A","FORMER DANS LE BATIMENT"},
        {"L PUIS A","RETIRER DE LA FILE"},
        {"X","ARMEE OU VILLAGEOIS"},
        {"B MAINTENU","ARRETER LE GROUPE"},
        {"R BREF","RECHERCHE  ASSAUT  OISIF"}
    };
    fill(top,0,0,255,191,INK);
    rect(top,3,3,252,188,GOLD);
    writeText(top,73,11,"AIDE DE JEU",2,GOLD);
    fill(top,9,29,246,29,BROWN);
    for (unsigned i=0;i<sizeof rows/sizeof rows[0];i++) {
        int y=38+i*13;
        if (!(i&1)) fill(top,8,y-3,247,y+8,ARGB16(1,6,6,7));
        writeText(top,13,y,rows[i][0],1,GOLD);
        writeText(top,89,y,rows[i][1],1,IVORY);
    }
}

static void drawPanel(void) {
    if (village && (game.state==TITLE || game.state==LOBBY || game.state==MAP_OPTIONS)) return;
    topReady=true;
    if (village && game.state==PAUSE) { quickHelp(); return; }
    int mx=village && skin?124:10, my=village && skin?51:58;
    if (village && skin) dmaCopy(skin->panel,top,256*192*2);
    for (int y=0;y<64;y++) {
        int offset=(y+my)*256+mx;
        dmaCopyHalfWords(3,minimap+y*128,top+offset,256);
        if (village && atlas.type && !atlas.visible)
            for (int x=0;x<128;x++) if (!visibility(x*10+5,y*10+5)) top[offset+x]=0x8000;
    }
    if (village) for (int p=0;p<places;p++) {
        Place *q=&place[p];
        if (!q->hp || !visibility(q->x,q->y)) continue;
        int x=mx+miniX(q->x),y=my+miniY(q->y);
        if (goods(q)) { pixel(top,x,y,GOLD); continue; }
        int r=q->kind==FORUM?2:1;
        for (int j=-r;j<=r;j++) for (int k=-r;k<=r;k++)
            pixel(top,x+k,y+j,q->red?RED:BLUE);
    }
    int flag=village?rallyCell(focus):-1;
    if (flag>=0) {
        int x=mx+miniX(mapX(flag)),y=my+miniY(mapY(flag));
        rect(top,x-2,y-2,x+2,y+2,GOLD);
    }
    rect(top,mx+miniX(cameraX),my+miniY(cameraY),
         mx+miniX(cameraX+255),my+miniY(cameraY+191),LIGHT);
    for (int i=0;i<population;i++) {
        Unit *u=units+i;
        if (village && u->red && visibility(u->x,u->y)<2) continue;
        int x=mx+miniX(u->x),y=my+miniY(u->y);
        u16 c=u->red?RED:u->selected?GOLD:village?MINT:((const u16 *)palette_bin)[11+2*(i/25)];
        pixel(top,x,y,c); pixel(top,x+1,y,c);
    }
    if (village && skin) { drawVillage(); return; }
    number(32,169,fps,1,22);
    number(122,169,freeKiB,1,24);
    number(224,169,village?countSide(false):population,1,25);
    if (village) { drawVillage(); return; }
    number(151,57,stats.selected,2,34);
    number(208,80,stats.moving,1,30);
    for (int i=0;i<4;i++) rect(top,151+24*i,108,171+24*i,124,
        lastGroup==i || lastGroup==4 ? GOLD:ARGB16(1,8,14,14));
    char text[72];
    if (demo==3) {
        snprintf(text,sizeof text,"%s  MIN %u IPS  %u KIO  %u RETARDS",
                 failed?"ECHEC":"FIN",fpsMin,minFree,missed);
    } else if (demo) {
        snprintf(text,sizeof text,"TEST %d/2  MIN %u IPS  %u RETARDS",demo,fpsMin,missed);
    } else {
        snprintf(text,sizeof text,"%s",drag?"RELACHEZ POUR SELECTIONNER":
                 stats.selected?"L + TAP  DEPLACER    R + PAD  VITE":"SELECT  VILLAGE  /  STYLET  SELECTION");
    }
    label(10,182,text,1,236,MINT);
}

static void fill(u16 *to,int a,int b,int x,int y,u16 c) {
    if (a<0) a=0;
    if (b<0) b=0;
    if (x>255) x=255;
    if (y>191) y=191;
    if (x<a || y<b) return;
    for (int j=b;j<=y;j++) {
        u16 *out=to+j*256;
        int i=a;
        if (i&1) out[i++]=c;
        u32 pair=(u32)c|((u32)c<<16);
        for (;i+1<=x;i+=2) *(u32 *)(out+i)=pair;
        if (i<=x) out[i]=c;
    }
}

static void centred(u16 *to,int mid,int y,const char *s,int scale,u16 color) {
    writeText(to,mid-(int)strlen(s)*5*scale/2,y,s,scale,color);
}

static void button(u16 *dst,int y,const char *name,const char *desc,bool primary) {
    if (skin) {
        fill(dst,17,y+2,238,y+38,BROWN);
        fill(dst,16,y,237,y+36,primary?ARGB16(1,14,7,3):ARGB16(1,8,4,2));
        rect(dst,16,y,237,y+36,GOLD);
        rect(dst,18,y+2,235,y+34,ARGB16(1,19,12,5));
        centred(dst,127,y+6,name,2,IVORY);
        centred(dst,127,y+24,desc,1,GOLD);
        return;
    }
    fill(dst,17,y+2,238,y+38,INK);
    fill(dst,16,y,237,y+36,primary?ARGB16(1,4,12,15):ARGB16(1,3,7,10));
    rect(dst,16,y,237,y+36,primary?GOLD:ARGB16(1,10,15,15));
    fill(dst,16,y,19,y+36,primary?GOLD:MINT);
    writeText(dst,29,y+6,name,2,LIGHT);
    writeText(dst,29,y+24,desc,1,primary?GOLD:MINT);
    writeText(dst,218,y+12,">",2,primary?GOLD:MINT);
}

static unsigned mapNumber=1, mapType=RIVERS;
static bool openVision,enterNumber;
static unsigned typed;
static const char *const geography[]={"","CONTINENT","RIVIERES","LACS"};

static void worldOptions(u16 *to) {
    char text[48];
    if (enterNumber) {
        fill(to,0,0,255,191,BROWN);
        snprintf(text,sizeof text,"CARTE    %04u",typed);
        centred(to,128,12,text,2,GOLD);
        centred(to,128,32,"NUMERO DE 1 A 9999    B  ANNULER",1,IVORY);
        static const char *const names[]={"1","2","3","4","5","6","7","8","9","<","0","OK"};
        for (int i=0;i<12;i++) {
            int x=13+77*(i%3),y=45+35*(i/3);
            fill(to,x,y,x+73,y+31,ARGB16(1,13,7,3));
            rect(to,x,y,x+73,y+31,GOLD);
            centred(to,x+37,y+10,names[i],2,IVORY);
        }
        return;
    }
    if (skin) paintPage(to,&skin->menu);
    else fill(to,0,0,255,191,INK);
    fill(to,9,7,246,184,BROWN);
    rect(to,9,7,246,184,GOLD);
    centred(to,128,15,"CARTE ALEATOIRE",2,GOLD);
    centred(to,128,35,"ANTIQUITE    2 JOUEURS    64 X 64",1,IVORY);
    for (int i=0;i<3;i++) {
        int x=17+i*75;
        bool current=mapType==(unsigned)i+1;
        fill(to,x,48,x+71,77,current?ARGB16(1,28,21,12):ARGB16(1,11,6,3));
        rect(to,x,48,x+71,77,GOLD);
        centred(to,x+36,60,geography[i+1],1,current?BROWN:IVORY);
    }
    snprintf(text,sizeof text,"CARTE   %04u",mapNumber);
    rect(to,66,82,187,104,GOLD);
    centred(to,128,90,text,1,IVORY);
    rect(to,17,82,62,104,GOLD); centred(to,40,87,"-",2,IVORY);
    rect(to,191,82,238,104,GOLD); centred(to,214,87,"+",2,IVORY);
    rect(to,17,109,238,129,GOLD);
    centred(to,128,116,openVision?"X  CARTE DEVOILEE":"X  CARTE A EXPLORER",1,IVORY);
    fill(to,17,135,238,162,ARGB16(1,16,8,2));
    rect(to,17,135,238,162,GOLD);
    centred(to,128,143,"COMMENCER",2,IVORY);
    centred(to,128,171,"B   RETOUR     Y   AUTRE NUMERO",1,GOLD);
}

static void fog(u16 *to) {
    if (!atlas.type || atlas.visible) return;
    for (int y=-(cameraY&7);y<192;y+=8) {
        int first=y<0?0:y,last=y+8>192?192:y+8;
        for (int x=-(cameraX&7);x<256;) {
            int state=visibility(cameraX+x,cameraY+y);
            int start=x<0?0:x;
            do x+=8; while (x<256 && visibility(cameraX+x,cameraY+y)==state);
            if (state==2) continue;
            int end=x>256?256:x;
            for (int j=first;j<last;j++) {
                u16 *line=to+j*256;
                if (!state) {
                    int i=start;
                    if (i&1) line[i++]=0x8000;
                    for (;i+1<end;i+=2) *(u32 *)(line+i)=0x80008000;
                    if (i<end) line[i]=0x8000;
                } else {
                    for (int i=start;i<end;i++) line[i]=0x8000|((line[i]&0x7bde)>>1);
                }
            }
        }
    }
}

static void movieCaption(unsigned index) {
    stats.magic=0x53564952; stats.version=1; stats.state=CINEMA;
    stats.village=1; stats.movieFrame=index;
    if (index) stats.movieDisplayed++;
    if (!index) {
        if (skin) {
            paintPage(terrain,&skin->title);
            for (int i=256*68;i<256*192;i++) terrain[i]=0x8000|((terrain[i]&0x7bde)>>1);
        } else {
            fill(terrain,0,0,255,191,BROWN);
            centred(terrain,128,40,"EMPIRES",2,GOLD);
        }
        for (int i=256*126;i<256*192;i++) terrain[i]=0x8000|((terrain[i]&0x7bde)>>1);
        rect(terrain,5,4,250,187,GOLD);
        fill(terrain,26,125,229,176,BROWN);
        rect(terrain,26,125,229,176,GOLD);
        rect(terrain,29,128,226,173,ARGB16(1,17,11,6));
        centred(terrain,128,136,"TOUCHEZ POUR PASSER",1,IVORY);
        rect(terrain,41,149,214,155,GOLD);
    } else {
        int elapsed=index/15;
        char line[24];
        snprintf(line,sizeof line,"%02d:%02d  /  03:03",elapsed/60,elapsed%60);
        fill(terrain,80,159,176,168,BROWN);
        centred(terrain,128,161,line,1,IVORY);
        fill(terrain,43,151,43+169*index/2752,153,GOLD);
    }
}

static void lobby(u16 *to) {
    fill(to,0,0,255,191,skin?BROWN:INK);
    rect(to,6,6,249,185,GOLD);
    centred(to,128,16,"DUEL LOCAL",2,GOLD);
    centred(to,128,37,"DEUX DS   DEUX CARTOUCHES",1,IVORY);
    if (connection==ROOM) {
        button(to,52,"CREER","A  ATTENDRE UN ADVERSAIRE",true);
        button(to,94,"REJOINDRE","X  TROUVER LA DS VOISINE",false);
        centred(to,128,140,"RIVIERES   BRONZE    CARTE OUVERTE",1,IVORY);
        centred(to,128,152,"CHAQUE JOUEUR COMMANDE LES BLEUS",1,IVORY);
    } else {
        static const char *const status[]={"","DEMARRAGE RADIO","RECHERCHE","CONNEXION",
            "SYNCHRONISATION","PRET","RADIO INDISPONIBLE","DELAI DEPASSE","ECART DE PARTIE","ADVERSAIRE PARTI"};
        centred(to,128,61,joining?"INVITE":"HOTE",1,GOLD);
        centred(to,128,86,status[connection],2,LIGHT);
        if (connection<LINKED) {
            centred(to,128,114,joining?"L AUTRE JOUEUR CHOISIT CREER":"L AUTRE JOUEUR CHOISIT REJOINDRE",1,IVORY);
            for (int k=0;k<8;k++) fill(to,85+k*11,132,91+k*11,134,k<=(int)(frame/5%8)?GOLD:IVORY);
        } else {
            centred(to,128,119,"VERIFIEZ LA VERSION ET LA DISTANCE",1,IVORY);
        }
    }
    centred(to,128,171,"B   RETOUR",1,GOLD);
}

static void drawOverlay(u16 *dst) {
    int state=game.state;
    char line[48];
    if (state==MAP_OPTIONS) { worldOptions(dst); return; }
    if (state==LOBBY) { lobby(dst); return; }
    if (state==TITLE) {
        if (skin) {
            paintPage(dst,&skin->menu);
            centred(dst,128,8,saveSerial?(saveNotice<0?"LECTURE IMPOSSIBLE":"R  REPRENDRE LA PARTIE"):"AOE I DS      ANTIQUITE",1,IVORY);
            centred(dst,128,184,"B  DUEL LOCAL       SELECT  TEST",1,IVORY);
            return;
        }
        fill(dst,0,0,255,191,INK);
        centred(dst,128,12,"AOE I DS",2,GOLD);
        if (saveSerial) {
            fill(dst,17,27,237,43,ARGB16(1,4,12,15));
            centred(dst,128,33,saveNotice<0?"LECTURE IMPOSSIBLE":"R  REPRENDRE LA SAUVEGARDE",1,MINT);
        } else centred(dst,128,33,"A   CARTE ALEATOIRE",1,MINT);
        button(dst,49,"BATAILLE","DETRUISEZ LE FORUM ROUGE",true);
        button(dst,94,"VILLAGE LIBRE","CONSTRUCTION SANS ADVERSAIRE",false);
        button(dst,139,"CONQUETE","PIERRE   L  AGE DU BRONZE",false);
        centred(dst,128,182,"B   DUEL LOCAL         SELECT   TEST",1,MINT);
        return;
    }
    fill(dst,12,11,243,180,skin?BROWN:INK);
    rect(dst,12,11,243,180,GOLD);
    centred(dst,128,23,state==WIN?"VICTOIRE":state==LOSS?"DEFAITE":"PAUSE",2,GOLD);
    if (state==PAUSE) {
        centred(dst,128,41,game.battle?"OBJECTIF  DETRUIRE LE FORUM ROUGE":"VILLAGE LIBRE",1,LIGHT);
        button(dst,52,"REPRENDRE","START  CONTINUER LA PARTIE",true);
        button(dst,93,"SAUVEGARDER",!canSave?"CARTE SD NON DISPONIBLE":
            saveNotice>0?"PARTIE ENREGISTREE":saveNotice<0?"ECHEC  VERIFIEZ LA CARTE":"R  ENREGISTRER SUR LA CARTE",false);
        button(dst,134,"ACCUEIL","QUITTER CETTE PARTIE",false);
        return;
    } else {
        snprintf(line,sizeof line,"%02d:%02d    VAINCUS %d    PERTES %d",game.time/1800,game.time/30%60,
                 game.kills,game.lost);
        centred(dst,128,48,line,1,LIGHT);
        centred(dst,128,63,state==WIN?"LE GUE EST A VOUS":"VOTRE FORUM EST TOMBE",1,MINT);
    }
    if (duel) { button(dst,106,"ACCUEIL","A   QUITTER LE DUEL",true); return; }
    button(dst,84,"REJOUER",atlas.type?"MEME CARTE ET MEMES POSITIONS":"NOUVELLE PARTIE AU GUE",true);
    button(dst,132,"ACCUEIL","CHOISIR UN AUTRE MODE",false);
}

static void paintBuildMenu(u16 *dst) {
    fill(dst,8,32,247,161,BROWN);
    rect(dst,9,33,246,160,GOLD);
    writeText(dst,17,44,menuPage?"BATIR 2/2  B BOIS  P PIERRE":"BATIR 1/2  B BOIS  P PIERRE",1,IVORY);
    writeText(dst,166,44,menuPage?"< RETOUR":"L + TAP ORDRE",1,GOLD);
    for (int k=0;k<8;k++) {
        int type=buildMenu[menuPage][k];
        if (type<0 && k!=7) continue;
        int x=13+116*(k/4),y=60+24*(k%4);
        bool locked=type>=0 && !unlocked(type);
        fill(dst,x,y,x+112,y+21,locked?ARGB16(1,9,8,7):type<0?ARGB16(1,8,13,16):ARGB16(1,27,22,15));
        rect(dst,x,y,x+112,y+21,locked?ARGB16(1,16,15,12):GOLD);
        if (type<0) {
            writeText(dst,x+29,y+8,menuPage?"< RETOUR":"SUITE >",1,IVORY);
            continue;
        }
        hudIcon(dst,x+1,y+1,type,false);
        int wood=woodPrice(type),stone=stonePrice(type);
        bool poor=stock[1]<wood || stock[3]<stone;
        char cost[22];
        if (wood && stone) snprintf(cost,sizeof cost,"%d B   %d P",wood,stone);
        else snprintf(cost,sizeof cost,"%d %c",wood+stone,wood?'B':'P');
        writeText(dst,x+26,y+4,siteName[type],1,locked?IVORY:BROWN);
        writeText(dst,x+26,y+13,cost,1,locked?GOLD:poor?ARGB16(1,19,3,1):INK);
    }
}

static void drawSites(u16 *dst) {
    for (int p=0;p<places;p++) {
        Place *q=place+p;
        int x=q->x-cameraX,y=q->y-cameraY;
        if (!q->hp || x< -32 || x>288 || y< -18 || y>232 || !visibility(q->x,q->y)) continue;
        if (q->kind==GAZELLE && (visibility(q->x,q->y)<2 || drawWildlife(dst,q,x,y))) continue;
        int kind=q->kind;
        int width=hasArt()?64:48;
        int artKind=eraArt(kind,q->red);
        const u16 *groveArt=q->work?NULL:grove(q);
        const u16 *icon=groveArt?groveArt:iconFor(artKind);
        int base=hasArt()?(kind==TREE || kind==BERRIES?36:30):38;
        if (focus==p) {
            for (int k=-24;k<=24;k++) {
                int h=(24-abs(k))/2;
                pixel(dst,x+k,y-h,LIGHT); pixel(dst,x+k,y+h,LIGHT);
            }
        }
        int left=x-width/2;
        for (int row=0;row<48;row++) {
            int scan=y-base+row;
            if ((unsigned)scan>=192) continue;
            int a=groveArt?0:spans[artKind][row].start,b=groveArt?64:spans[artKind][row].end;
            if (a+left<0) a=-left;
            if (b+left>256) b=256-left;
            if (a>=b) continue;
            const u16 *src=icon+row*width;
            u16 *out=dst+scan*256;
            for (int col=a;col<b;col++) if (src[col]) {
                u16 shade=src[col];
                // Red fabric and shields for enemy structures.
                if (q->red && (shade>>10&31)>(shade&31)+5 && (shade>>10&31)>(shade>>5&31)+3)
                    shade=(shade&0x83e0)|((shade&31)<<10)|((shade>>10)&31);
                out[left+col]=shade;
            }
        }
        u16 c=q->red?RED:BLUE;
        if (!q->work && (q->red || recruitRole(q)>=0)) {
            fill(dst,x+7,y-31,x+7,y-16,INK);
            fill(dst,x+8,y-31,x+17,y-26,c);
            fill(dst,x+8,y-31,x+15,y-31,LIGHT);
        }
        if (kind==FORUM || q->queue || q->work || focus==p) {
            int hp=q->hp*34/hpLimit(q);
            if (q->queue) hp=34-q->timer*34/trainTime(kind);
            if (q->work) hp=34-q->work*34/(q->kind==HOUSE?480:q->kind==FARM?360:900);
            if (!goods(q) || q->work) {
                fill(dst,x-18,y-35,x+17,y-32,INK);
                fill(dst,x-17,y-34,x-18+hp,y-33,q->work||q->queue?GOLD:c);
            }
        }
    }
    if (game.battle) for (int i=0;i<16;i++) {
        Effect *e=effects+i;
        if (!e->life) continue;
        int x=e->tx-cameraX,y=e->ty-cameraY;
        if (e->arrow && e->life>1) {
            x+=(e->x-e->tx)*e->life/9; y+=(e->y-e->ty)*e->life/9-e->life*(9-e->life)/2;
            fill(dst,x-2,y,x+2,y,INK);
            pixel(dst,x,y-1,GOLD);
        } else {
            int r=(10-e->life)/2;
            for (int a=-1;a<=1;a+=2) for (int b=-1;b<=1;b+=2) {
                pixel(dst,x+a*r,y+b*r,GOLD);
                pixel(dst,x+a*(r+1),y+b*(r+1),LIGHT);
            }
        }
    }
    fog(dst);
    int flag=rallyCell(focus);
    if (flag>=0) {
        int x=mapX(flag)-cameraX,y=mapY(flag)-cameraY;
        fill(dst,x-1,y-23,x+1,y,INK);
        fill(dst,x,y-22,x,y-1,IVORY);
        for (int k=0;k<12;k++) {
            int h=(11-k)/3;
            fill(dst,x+1+k,y-19-h,x+1+k,y-19+h,GOLD);
        }
        for (int k=-8;k<=8;k++) {
            int h=(8-abs(k))/2;
            pixel(dst,x+k,y-h,GOLD); pixel(dst,x+k,y+h,GOLD);
        }
    }
    if (menu) paintBuildMenu(dst);
}

static void copyGround(u16 *dst) {
    if (!village || !atlas.type) {
        int x=clamp(cameraX-ORIGIN_X,0,FIXED_WIDTH-256);
        int y=clamp(cameraY-ORIGIN_Y,0,FIXED_HEIGHT-192);
        const u16 *src=ground+y*FIXED_WIDTH+x;
        for (int j=0;j<192;j++)
            dmaCopyHalfWords(3,src+j*FIXED_WIDTH,dst+256*j,512);
        return;
    }
    // Outside the compressed row is empty space, not another row of pixels.
    for (int j=0;j<192;j++,dst+=256) {
        Row row=diamondRow(cameraY+j);
        int left=clamp(row.edge-cameraX,0,256);
        int right=clamp(WIDTH-row.edge-cameraX,0,256);
        if (right>left) {
            int offset=row.start+(cameraX+left-row.edge);
            dmaCopyHalfWords(3,ground+offset,dst+left,2*(right-left));
        }
        for (int i=0;i<left;i++) dst[i]=0x8000;
        for (int i=right;i<256;i++) dst[i]=0x8000;
    }
}

// Write to an invisible VRAM page. A stationary camera needs no terrain copy.
static bool prepareMap(void) {
    static int prevX=-999,prevY;
    static bool overlay;
    if (cameraX==prevX && cameraY==prevY && !overlay && !drag && !markerTicks && !landDirty) return false;
    landDirty=false;
    prevX=cameraX; prevY=cameraY; overlay=drag || markerTicks;
    u16 *dst=terrain+65536*(1-page);
    if (village && (game.state==TITLE || game.state==LOBBY || game.state==MAP_OPTIONS)) { drawOverlay(dst); return true; }
    if (village && overview) {
        fill(dst,0,0,255,191,BROWN);
        centred(dst,128,10,"CARTE DU MONDE",2,GOLD);
        for (int j=0;j<64;j++) for (int i=0;i<128;i++) {
            u16 color=visibility(i*10+5,j*10+5)?minimap[j*128+i]:0x8000;
            int k=(32+2*j)*256+2*i;
            dst[k]=dst[k+1]=dst[k+256]=dst[k+257]=color;
        }
        for (int p=0;p<places;p++) {
            Place *q=place+p;
            if (!q->hp || !visibility(q->x,q->y)) continue;
            int x=2*miniX(q->x),y=32+2*miniY(q->y);
            int r=goods(q)?1:2;
            fill(dst,x-r,y-r,x+r,y+r,goods(q)?GOLD:q->red?RED:BLUE);
        }
        for (int i=0;i<population;i++) {
            Unit *u=units+i;
            if (u->red && visibility(u->x,u->y)<2) continue;
            int x=2*miniX(u->x),y=32+2*miniY(u->y);
            fill(dst,x-1,y-1,x+1,y+1,u->red?RED:LIGHT);
        }
        rect(dst,2*miniX(cameraX),32+2*miniY(cameraY),2*miniX(cameraX+255),32+2*miniY(cameraY+191),IVORY);
        centred(dst,128,173,"TAP  CENTRER     L+TAP  ORDRE     B  RETOUR",1,IVORY);
        return true;
    }
    copyGround(dst);
    if (village) {
        drawSites(dst);
        if (game.state!=PLAY) { drawOverlay(dst); return true; }
    }
    if (village && placing && pen) {
        int k=buildCell(px+cameraX,py+cameraY);
        int x=k>=0?mapX(k)-cameraX:px, y=k>=0?mapY(k)-cameraY:py;
        int width=hasArt()?64:48;
        const u16 *pic=iconFor(eraArt(placing,false));
        for (int r=0;r<48;r++) for (int c=r%2;c<width;c+=2) {
            u16 color=pic[r*width+c];
            if (color) pixel(dst,x-width/2+c,y-(hasArt()?30:38)+r,color);
        }
        for (int i=-21;i<=21;i++) {
            int dy=(21-abs(i))/2;
            pixel(dst,x+i,y-dy,k>=0?MINT:RED);
            pixel(dst,x+i,y+dy,k>=0?MINT:RED);
        }
        landDirty=true;
    } else if (drag) {
        rect(dst,x0+1,y0+1,px+1,py+1,INK);
        rect(dst,x0,y0,px,py,LIGHT);
    }
    if (markerTicks) {
        int x=markerX-cameraX,y=markerY-cameraY;
        int w=5+markerTicks/4;
        for (int i=-w;i<=w;i++) {
            int k=(w-abs(i))/2;
            pixel(dst,x+i,y-k,MINT);
            pixel(dst,x+i,y+k,LIGHT);
        }
    }
    return true;
}

static unsigned prepareTroops(void) {
    oamClear(&oamMain,0,128);
    if (village && (game.state!=PLAY || overview)) return 0;
    if (hasArt()) return drawWorkers();
    unsigned visible=0;
    for (int i=0;i<population;i++) {
        Unit *u=units+i;
        int x=u->x-cameraX-8,y=u->y-cameraY-13;
        bool hide=x<=-16 || x>=256 || y<=-16 || y>=192 || menu || (village && u->red && visibility(u->x,u->y)<2);
        visible+=!hide;
        int phase=(frame/(u->left?3:12)+i)%4;
        static const int group[ROLES]={4,0,6,8,10,12,14,16};
        int team=village?group[u->role]+u->red:i/25;
        int sprite=team*8+4*u->selected+phase;
        oamSet(&oamMain,i,x,y,0,0,SpriteSize_16x16,SpriteColorFormat_256Color,
               figures[sprite],-1,false,hide,u->flip,false,false);
    }
    return visible;
}

static void openMenu(int state) {
    bool changeHeader=(state==TITLE || game.state==TITLE || game.state==PAUSE);
    game.state=state;
    saveNotice=0;
    cancelAction(); pen=drag=overview=false; holdY=holdB=0;
    armedL=armedR=rightTap=false;
    markerTicks=0;
    oamClear(&oamMain,0,128);
    back=(const u16 *)village_bin;
    if (state==TITLE || state==MAP_OPTIONS || state==LOBBY) intro();
    else if (changeHeader) dmaCopy(back,top,256*192*2);
}

static void beginMatch(int mode) {
    if (mode==4) newWorld(mapType,mapNumber,openVision);
    else if (mode==3) startBronze();
    else if (mode==2) startConquest();
    else startVillage(mode==1);
    openMenu(PLAY);
    dmaCopy(back,top,256*192*2);
    missed=0; fpsMin=30; minFree=4096;
}

static bool screenInput(unsigned keys,unsigned down) {
    int y=-1;
    if (keys&KEY_TOUCH) {
        touchPosition t; touchRead(&t);
        pen=true; px=t.px; py=t.py;
    } else if (pen) {
        pen=false;
        if (px>=16 && px<=238) y=py;
    }
    if (game.state==MAP_OPTIONS) {
        if (enterNumber) {
            if (down&KEY_B) enterNumber=false;
            else if (px>=13 && px<244 && y>=45 && y<185) {
                unsigned n=(y-45)/35*3+(px-13)/77;
                if (n==9) typed/=10;
                else if (n==11) { if (typed) mapNumber=typed; enterNumber=false; }
                else if (typed<1000) typed=typed*10+(n==10?0:n+1);
            }
            landDirty=true;
            return false;
        }
        if ((down&KEY_B) || (y>=165 && y<183 && px<110)) openMenu(TITLE);
        else if ((down&(KEY_START|KEY_A)) || (y>=134 && y<=163)) beginMatch(4);
        else if ((down&KEY_X) || (y>=108 && y<=131)) openVision=!openVision;
        else if (down&KEY_LEFT) mapType=mapType==LAND?LAKES:mapType-1;
        else if (down&KEY_RIGHT) mapType=mapType%3+1;
        else if (y>=47 && y<=78) mapType=clamp(1+(px-17)/75,1,3);
        else if (y>=81 && y<=105 && px>=66 && px<188) { enterNumber=true; typed=0; }
        else if ((down&KEY_UP) || (y>=81 && y<=105 && px>=188)) mapNumber=mapNumber%9999+1;
        else if ((down&KEY_DOWN) || (y>=81 && y<=105 && px<65)) mapNumber=mapNumber==1?9999:mapNumber-1;
        else if ((down&KEY_Y) || (y>=165 && px>=110)) mapNumber=(frame*617+mapNumber)%9999+1;
        if (down || y>=0) landDirty=true;
        return false;
    }
    if (game.state==TITLE) {
        if ((down&KEY_B) || (y>=182 && px<140)) openMenu(LOBBY);
        else if (saveSerial && ((down&KEY_R) || (skin?(y>=0 && y<20):(y>=27 && y<=43)))) {
            if (resumeSave()) { openMenu(PLAY); dmaCopy(back,top,256*192*2); }
            else { openMenu(TITLE); saveNotice=-1; }
        } else if ((down&KEY_A) || (y>=21 && y<=48)) {
            mapNumber=(frame*617+mapNumber)%9999+1;
            enterNumber=false;
            openMenu(MAP_OPTIONS);
        } else if ((down&KEY_START) || (y>=49 && y<=85)) beginMatch(true);
        else if ((down&KEY_X) || (y>=(skin?87:94) && y<=(skin?119:130))) beginMatch(false);
        else if ((down&KEY_L) || (skin && y>=156 && y<=181)) beginMatch(3);
        else if ((down&KEY_Y) || (y>=(skin?122:139) && y<=175)) beginMatch(2);
    } else if (game.state==PAUSE && ((down&KEY_R) || (y>=93 && y<=129))) {
        saveNotice=writeSave()?1:-1; landDirty=true;
    } else if (game.state==PAUSE && y>=52 && y<=88) openMenu(PLAY);
    else if (y>=132 && y<=170) openMenu(TITLE);
    else if ((down&(KEY_START|KEY_A)) || (game.state==PAUSE && (down&KEY_B)) || (y>=84 && y<=120)) {
        if (game.state==PAUSE) openMenu(PLAY);
        else if (atlas.type) { mapType=atlas.type; mapNumber=atlas.seed; openVision=atlas.visible; beginMatch(4); }
        else beginMatch(realm.conquest?1+realm.conquest:game.battle);
    }
    return false;
}

static void controls(unsigned keys,unsigned down,int x,int y) {
    if (village && (down&KEY_START)) { openMenu(PAUSE); return; }
    if (down&KEY_SELECT) {
        demo=0; pen=drag=overview=false; holdY=holdB=0; cancelAction();
        armedL=armedR=rightTap=false;
        if (village) {
            saved.x=cameraX; saved.y=cameraY; saved.count=population;
            saved.group=lastGroup; saved.orders=orders;
            saved.steps=traversals; saved.errors=pathErrors;
            memcpy(saved.people,units,sizeof saved.people);
            village=false; resetWorld();
        } else {
            resetWorld(); village=true; villageGrid(true);
            cameraX=saved.x; cameraY=saved.y; population=saved.count;
            lastGroup=saved.group; orders=saved.orders;
            traversals=saved.steps; pathErrors=saved.errors;
            memcpy(units,saved.people,sizeof saved.people);
        }
        back=(const u16 *)(village?village_bin:panel_bin);
        if (village && (game.state==TITLE || game.state==LOBBY || game.state==MAP_OPTIONS)) intro();
        else dmaCopy(back,top,256*192*2);
        landDirty=true;
        oamClear(&oamMain,0,128);
        return;
    }
    if (!village && (down&KEY_START)) {
        resetWorld(); pen=drag=false;
        if (demo) { demo=0; failed=0; return; }
        demo=1; demoTick=0; failed=missed=0; minFree=4096; fpsMin=30;
        selectGroup(4);
        sendTo(370+ORIGIN_X,240+ORIGIN_Y);
    }
    if (demo) return;
    if (village && (down&(KEY_A|KEY_B|KEY_X|KEY_Y))) {
        armedL=armedR=0;
        tapped=-1;
    }
    if (village && !overview && (down&KEY_B) && (menu || placing || aiming)) {
        if (aiming) rallyMode(); else cancelAction();
        pen=drag=rightTap=false;
        return;
    }
    if (village && !overview && aiming && (down&KEY_A)) { cancelRecruit(); return; }
    if (village && !overview && !menu && !placing && selectionCount() && (down&KEY_B)) holdB=1;
    if (village && holdB) {
        if (keys&KEY_B) {
            if (holdB<13 && ++holdB==13) stopGroup();
            pen=drag=false;
            return;
        }
        if (holdB<13) { cancelAction(); selectGroup(-1); }
        holdB=0;
    } else if (!overview && (down&KEY_B)) { cancelAction(); selectGroup(-1); }
    if (!overview && (down&KEY_X)) {
        if (village) { chooseClass(countClass(true,false)>0 && !countClass(true,true)); acknowledge(PICK_UNIT); }
        else { cancelAction(); selectGroup(4); }
    }
    // Closing the overview consumes the whole Y press. Releasing it must
    // not undo the camera jump by also taking the short-press shortcut.
    if (village && !menu && !placing && !overview && (keys&KEY_Y) && (holdY || (down&KEY_Y))) {
        if (++holdY>=12) {
            overview=true; pen=drag=false; holdY=0; landDirty=true; markerTicks=0;
        }
    }
    if (overview) {
        armedL=armedR=0;
        if (!(keys&KEY_Y)) holdY=0;
        if (down&(KEY_B|KEY_Y)) {
            overview=false; landDirty=true; pen=rightTap=false; holdY=0;
        } else if (keys&KEY_TOUCH) {
            if (!pen) rightTap=false;
            if (keys&KEY_L) rightTap=true;
            px=x; py=y; pen=true;
        } else if (pen) {
            if (py>=32 && py<160) {
                int wx=atlas.type?px*WIDTH/256:ORIGIN_X+px*15/4;
                int wy=atlas.type?(py-32)*HEIGHT/128:ORIGIN_Y+(py-32)*15/4;
                if (rightTap) villageTap(wx-cameraX,wy-cameraY,true);
                else cameraTo(wx,wy);
            }
            overview=pen=rightTap=false; landDirty=true;
        }
        return;
    }
    if (village && holdY && !(keys&KEY_Y)) {
        holdY=0;
        int side=WIDTH/2+20;
        int p=game.battle && (place[0].x<side?cameraX+128<side:cameraX+128>=side) && visibility(place[RED_FORUM].x,place[RED_FORUM].y)?RED_FORUM:0;
        if (game.battle && !visibility(place[RED_FORUM].x,place[RED_FORUM].y)) message("EXPLOREZ LA CARTE POUR TROUVER LE FORUM");
        cameraTo(place[p].x,place[p].y);
    }
    int dx=!!(keys&KEY_RIGHT)-!!(keys&KEY_LEFT);
    int dy=!!(keys&KEY_DOWN)-!!(keys&KEY_UP);
    if (village) {
        if (down&KEY_L) armedL=SHOULDER_WINDOW;
        if (down&KEY_R) armedR=(!menu && !placing && !aiming)?SHOULDER_WINDOW:0;
        if (pen || (keys&(KEY_TOUCH|KEY_UP|KEY_DOWN|KEY_LEFT|KEY_RIGHT))) armedL=armedR=0;
        if (armedL && (keys&KEY_L)) armedL--;
        if (armedR && (keys&KEY_R)) armedR--;
        if (armedR && !(keys&KEY_R)) {
            armedR=false;
            specialAction();
        }
        if (armedL && !(keys&KEY_L)) {
            armedL=false;
            if (focus>=0) rallyMode();
            else if (countClass(false,true)) {
                menu=!menu && !placing; menuPage=0; placing=0; landDirty=true; hint=NULL;
            } else message("L + STYLET  DONNER UN ORDRE");
        }
    }
    if (down&KEY_A) { if (village) villageAction(); else recenter(); }
    if (!village && (keys&KEY_L)) {
        if (down&KEY_UP) selectGroup(0);
        if (down&KEY_RIGHT) selectGroup(1);
        if (down&KEY_DOWN) selectGroup(2);
        if (down&KEY_LEFT) selectGroup(3);
    } else if (!pen && !(keys&KEY_TOUCH) && !menu && (dx || dy)) {
        int speed=(keys&KEY_R)?4:1;
        moveCamera(4*dx*speed,3*dy*speed);
    }
    if (keys&KEY_TOUCH) {
        px=x; py=y;
        if (placing) landDirty=true;
        if (!pen) { x0=px; y0=py; pen=true; rightTap=false; }
        // L may be released a frame before the pen without losing the order.
        if (keys&KEY_L) { rightTap=true; drag=false; }
        if (!rightTap && (abs(x0-px)>4 || abs(y0-py)>4)) drag=true;
    } else if (pen) {
        if (drag && !menu && !placing && !aiming) {
            cancelAction(); tapped=-1; selectArea(x0,y0,px,py);
            if (village && selectionCount()) acknowledge(PICK_UNIT);
        }
        else if (village) villageTap(px,py,rightTap);
        else if (rightTap) sendTo(cameraX+px,cameraY+py);
        else { selectGroup(-1); tap(px,py); }
        drag=pen=rightTap=false;
    }
}

typedef struct {
    bool pen,drag,overview;
    uint8_t armedL,armedR;
    bool rightTap;
    unsigned holdY,holdB,held;
    int x0,y0,px,py;
} Cursor;
static Cursor cursor[2];
static unsigned exitHeld;

static void applyControls(int side,Pad pad) {
    Cursor *c=cursor+side;
    pen=c->pen; drag=c->drag; overview=c->overview; holdY=c->holdY; holdB=c->holdB;
    armedL=c->armedL; armedR=c->armedR; rightTap=c->rightTap;
    x0=c->x0; y0=c->y0; px=c->px; py=c->py;
    unsigned keys=pad.keys&~(KEY_START|KEY_SELECT);
    controls(keys,keys&~c->held,pad.x,clamp(pad.y,0,191));
    *c=(Cursor){pen,drag,overview,armedL,armedR,rightTap,holdY,holdB,keys,x0,y0,px,py};
}

static void showCursor(int side) {
    Cursor *c=cursor+side;
    pen=c->pen; drag=c->drag; overview=c->overview; holdY=c->holdY; holdB=c->holdB;
    armedL=c->armedL; armedR=c->armedR; rightTap=c->rightTap;
    x0=c->x0; y0=c->y0; px=c->px; py=c->py;
}

static void finishLink(int error) {
    radioClose();
    startVillage(false);
    connection=error;
    openMenu(error?LOBBY:TITLE);
}

static void wireless(unsigned keys,unsigned down,int x,int y) {
    if (game.state==LOBBY) {
        if ((down&KEY_B) || ((down&KEY_TOUCH) && y>=160)) {
            bool back=connection==ROOM;
            radioClose();
            openMenu(back?TITLE:LOBBY);
            return;
        }
        if (connection==ROOM) {
            bool host=(down&KEY_A) || ((down&KEY_TOUCH) && y>=52 && y<=91);
            bool guest=(down&KEY_X) || ((down&KEY_TOUCH) && y>=94 && y<=133);
            if (host || guest) {
                radioStart(guest,(vblanks*1664525u+1013904223u)^(guest?0xf0000000:0));
                landDirty=true;
            }
        }
        int previous=connection;
        radioPoll((Pad){0});
        if (connection!=previous || !(frame%5)) landDirty=true;
        if (connection==LINKED) {
            memset(cursor,0,sizeof cursor);
            exitHeld=0;
            startDuel(joining);
            openMenu(PLAY);
            dmaCopy(back,top,256*192*2);
            missed=0; fpsMin=30; minFree=4096;
        }
        return;
    }
    if (game.state!=PLAY) {
        // Keep retransmitting the final inputs until the other console catches up.
        radioPoll((Pad){0});
        if ((down&(KEY_A|KEY_B|KEY_START)) || ((down&KEY_TOUCH) && y>=106 && y<=144)) finishLink(ROOM);
        return;
    }
    exitHeld=keys&KEY_START?exitHeld+1:0;
    if (exitHeld>44) { finishLink(ROOM); return; }
    if (exitHeld==1) message("MAINTENIR START POUR QUITTER LE DUEL");
    radioPoll((Pad){keys,x,y});
    if (connection>LINKED) { finishLink(connection); return; }
    Pad input[2];
    if (!radioStep(input)) return;
    if (guestView) swapCamp();
    applyControls(0,input[0]);
    swapCamp();
    applyControls(1,input[1]);
    swapCamp();
    simulate();
    villageTick();
    radioCheck();
    if (localGuest) swapCamp();
    showCursor(localGuest);
    if (game.state!=PLAY) { landDirty=true; overview=false; }
}

static void handleInput(void) {
    scanKeys();
    unsigned keys=keysHeld(), down=keysDown();
    int x=0,y=0;
    if (keys&KEY_TOUCH) {
        touchPosition t; touchRead(&t);
        x=clamp(t.px,0,255); y=clamp(t.py,0,191);
    }
    if (duel || game.state==LOBBY) { wireless(keys,down,x,y); return; }
    if (village && game.state!=PLAY && !(down&KEY_SELECT)) {
        screenInput(keys,down);
        return;
    }
    controls(keys,down,x,y);
}

static void runTest(void) {
    if (!demo || demo==3) return;
    demoTick++;
    if (demoTick>2800 || pathErrors) { failed=1; demo=3; return; }
    int total=0;
    for (int i=0;i<COUNT;i++) total+=units[i].x;
    moveCamera(clamp(total/COUNT-cameraX-128,-2,2),0);
    if (movingCount()) return;
    if (demo==1) {
        demo=2;
        sendTo(590+ORIGIN_X,240+ORIGIN_Y);
    } else {
        for (int i=0;i<COUNT;i++) if (units[i].at!=units[i].dest) failed=1;
        demo=3;
    }
}

int main(void) {
    setup();
    unsigned last=vblanks,stamp=last,draws=0;
    while (1) {
        handleInput();
        if (!duel && (!village || game.state==PLAY)) simulate();
        if (village && game.state==PLAY) {
            if (!duel) villageTick();
            if (game.battle) {
                for (int i=0;i<16;i++) if (effects[i].life || game.state!=PLAY) { landDirty=true; break; }
            }
        }
        runTest();
        updateTerrain();
        if (game.state!=PLAY) overview=false;
        if (overview && frame%5==0) landDirty=true;
        bool swap=prepareMap();
        stats.visible=prepareTroops();
        do { swiWaitForVBlank(); } while (vblanks-last<2);
        unsigned now=vblanks;
        if (now-last>2 && demo!=3) missed++;
        last=now;
        if (swap) { page=1-page; bgSetMapBase(mainBg,page*8); }
        oamUpdate(&oamMain);
        // Stage the entire HUD in bank D. Never clear a value on the live screen.
        if (topReady) { dmaCopy(top,visibleTop,256*192*2); topReady=false; }
        draws++; frame++;
        if (now-stamp>=60) {
            fps=(60*draws+(now-stamp)/2)/(now-stamp);
            if (((demo && demo!=3) || (village && game.state==PLAY)) && fps<fpsMin) fpsMin=fps;
            stamp=now; draws=0;
        }
        freeKiB=((uintptr_t)getHeapLimit()-(uintptr_t)getHeapEnd())/1024;
        if (freeKiB<minFree) minFree=freeKiB;
        stats.version=1; stats.vblank=now; stats.selected=selectionCount();
        stats.moving=movingCount(); stats.orders=orders; stats.errors=pathErrors+(demo?failed:0);
        stats.freeKiB=freeKiB; stats.fps=fps; stats.missed=missed;
        stats.cx=cameraX; stats.cy=cameraY; stats.steps=traversals;
        stats.demo=demo; stats.minFree=minFree; stats.minFPS=fpsMin;
        stats.dsMode=!isDSiMode(); stats.drag=drag;
        stats.village=village; stats.people=population; stats.housing=housing;
        stats.training=training; stats.places=places; stats.deposits=deposits;
        stats.menu=menu; stats.placing=placing;
        for (int i=0;i<4;i++) stats.stock[i]=stock[i];
        unsigned carry=0;
        for (int i=0;i<population;i++) if (units[i].selected) carry+=job[i].carry;
        stats.carry=carry;
        stats.fieldCount=fieldsBuilt; stats.shared=sharedPaths; stats.individual=individualPaths;
        for (int i=0;i<COUNT;i++) { stats.at[i]=units[i].at; stats.dest[i]=units[i].dest; }
        if (!village) {
            stats.frame=frame; stats.magic=0x53564952;
            if ((frame%3)==1) drawPanel();
            continue;
        }
        stats.state=game.state; stats.battle=game.battle; stats.time=game.time;
        stats.serial=saveSerial; stats.snapshot=saveOffset; stats.length=saveLength; stats.storage=canSave;
        stats.seed=game.state==MAP_OPTIONS?mapNumber:atlas.seed;
        stats.type=game.state==MAP_OPTIONS?mapType:atlas.type;
        stats.visibleMap=game.state==MAP_OPTIONS?openVision:atlas.visible;
        stats.explored=knownArea;
        stats.mapX=place[0].x; stats.mapY=place[0].y;
        stats.redX=place[RED_FORUM].x; stats.redY=place[RED_FORUM].y;
        stats.rivalVisible=visibility(place[RED_FORUM].x,place[RED_FORUM].y);
        stats.ui=skin!=NULL; stats.vox=voicesLoaded;
        stats.spoken=voiceCount; stats.lastVoice=lastVoice;
        stats.fx=effectsLoaded; stats.played=soundsPlayed;
        stats.allies=countSide(false); stats.soldiers=countClass(true,false);
        stats.archers=0;
        for (int i=0;i<population;i++) stats.archers+=!units[i].red && units[i].role==BOW;
        stats.enemies=population-stats.allies;
        stats.home=place[0].hp; stats.rival=game.battle?place[RED_FORUM].hp:0;
        stats.kills=game.kills; stats.lost=game.lost; stats.hits=game.hits;
        stats.waves=game.waves; stats.raid=game.raid;
        stats.toolAge=game.toolAge; stats.tools=game.tools; stats.axes=game.axes; stats.upgraded=game.axemen;
        stats.age=realm.age; stats.conquest=realm.conquest;
        stats.redFood=realm.redStock[0]; stats.redWood=realm.redStock[1]; stats.redUnits=realm.redUnits;
        stats.redDeposits=realm.redDeposits; stats.redAge=realm.redAge;
        stats.wheel=realm.wheel; stats.architecture=realm.architecture; stats.redBuildings=0;
        stats.focusKind=focus>=0 && !place[focus].red && !place[focus].work?place[focus].kind+1:0;
        stats.selectedArmy=countClass(true,true); stats.selectedWorkers=stats.selected-stats.selectedArmy;
        stats.overview=overview;
        stats.duel=duel; stats.localGuest=localGuest; stats.connection=connection;
        stats.linkTick=linkTick; stats.silence=silence;
        stats.aiming=aiming;
        stats.flag=rallyCell(focus)+1;
        stats.flagSite=stats.flag?dispatch.flag[focus].site:0;
        stats.lastDelivery=lastDelivery+1;
        stats.autoWork=stats.foodToGranary=0;
        for (int i=0;i<population;i++) if (!units[i].red) {
            if (job[i].task==HARVEST || job[i].task==DROP) stats.autoWork++;
            if (job[i].task==DROP && place[job[i].drop].kind==GRANARY) stats.foodToGranary++;
        }
        stats.huntX=stats.huntY=stats.huntHP=0;
        stats.queued=0; stats.built=0; stats.barracksX=stats.barracksY=0;
        for (int p=0;p<places;p++) {
            Place *q=place+p;
            if (q->kind==GAZELLE && q->hp && !stats.huntX && visibility(q->x,q->y)==2) {
                stats.huntX=q->x; stats.huntY=q->y; stats.huntHP=q->hp;
            }
            stats.queued+=q->queue;
            if (q->hp && !q->work) {
                if (q->red) { stats.redBuildings|=1u<<q->kind; continue; }
                stats.built|=1u<<q->kind;
                if (q->kind==BARRACKS) { stats.barracksX=q->x; stats.barracksY=q->y; }
            }
        }
        stats.frame=frame; stats.magic=0x53564952;
        if ((frame%3)==1) drawPanel();
    }
}
