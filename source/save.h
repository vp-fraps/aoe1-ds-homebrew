#pragma once
#include <stdbool.h>
#include <stdint.h>

extern uint32_t saveSerial, saveOffset, saveLength;
extern bool canSave;
void detectSaves(bool available);
bool writeSave(void);
bool resumeSave(void);
