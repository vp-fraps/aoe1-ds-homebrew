#!/bin/sh
set -eu
ulimit -c 0
mkdir -p .local/host
gcc -std=c11 -O2 -Wall -Wextra -Werror -fsanitize=undefined,address -fno-sanitize-recover=all \
    -Isource -Itests tests/cartes.c source/duel.c source/maps.c source/sim.c \
    source/war.c source/realm.c source/village.c -o .local/host/cartes
./.local/host/cartes
