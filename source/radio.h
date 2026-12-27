#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct { uint16_t keys; uint8_t x,y; } Pad;
enum { ROOM, RADIO_START, FINDING, CONNECTING, PAIRING, LINKED, NO_RADIO, TIMEOUT, OUT_OF_SYNC, LEFT };
extern int connection;
extern bool joining;
extern unsigned silence,linkTick;
void radioStart(bool client,unsigned nonce);
void radioClose(void);
void radioPoll(Pad input);
bool radioStep(Pad both[2]);
void radioCheck(void);
