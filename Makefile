# Assets are generated before Make examines BINDIRS.
BLOCKSDS ?= /opt/blocksds/core
NAME := AoE1DS
GAME_TITLE := AOE I DS
GAME_SUBTITLE := Homebrew Gold
GAME_AUTHOR := vp-fraps / homebrew
ARM7ELF := $(BLOCKSDS)/sys/arm7/main_core/arm7_dswifi.elf
LIBS := -ldswifi9_noip -lnds9
LIBDIRS := $(BLOCKSDS)/libs/dswifi
ifeq ($(TEST_LINK),1)
NAME := AoE1Cable
DEFINES += -DRIVES_TEST_LINK
endif
BINDIRS := assets
CFLAGS += -Wextra -Werror
include $(BLOCKSDS)/sys/default_makefiles/rom_arm9/Makefile
