#pragma once
#include "sim.h"

// The fixed scenario uses the full rectangular buffer. Generated landscapes
// store only the diamond, in contiguous rows for fast DMA on the DS. Each
// half grows by four pixels per row. A guard contains tiles on the boundary.
enum {
    GROUND_WORDS=FIXED_WIDTH*FIXED_HEIGHT,
    TERRAIN_GUARD=20,
    DIAMOND_WORDS=HEIGHT*(HEIGHT-2+2*TERRAIN_GUARD)
};
_Static_assert(DIAMOND_WORDS<=GROUND_WORDS,"Generated world exceeds terrain budget");

typedef struct { int start, edge; } Row;
static inline Row diamondRow(int y) {
    int rank=y<HEIGHT/2?y:HEIGHT-1-y;
    int length=4*rank+2*TERRAIN_GUARD;
    int before=rank*(2*rank-2+2*TERRAIN_GUARD);
    return (Row){y<HEIGHT/2?before:DIAMOND_WORDS-before-length,(WIDTH-length)/2};
}

static inline int diamondIndex(int x,int y) {
    Row row=diamondRow(y);
    return row.start+(x-row.edge);
}
