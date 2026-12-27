#pragma once
enum { START_BUILD, HAMMER, CHOP, PICK_FRUIT, SWORD, ARROW, ARROW_ALT, FX_COUNT };
extern unsigned effectsLoaded, soundsPlayed;
void initEffects(void);
void playEffect(int id,int x,int y);
enum { PICK_UNIT, WALK_UNIT, BUILD_UNIT, GATHER_FOOD, GATHER_WOOD, GATHER_ORE, ATTACK_UNIT, HUNT_UNIT };
extern unsigned voicesLoaded,voiceCount,lastVoice;
void acknowledge(int action);
