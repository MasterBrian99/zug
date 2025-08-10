#include "zug/perft.h"

#include <assert.h>

#include "zug/legal.h"
#include "zug/move.h"
#include "zug/movegen.h"
#include "zug/position.h"

/* Count perft nodes at `depth` from a MUTABLE position: the caller's
 * make/unmake happens in place, no copying per recursion. depth == 0
 * yields 1 (the position itself is one leaf); depth == 1 yields the
 * legal move count without recursing, so the last ply never pays for
 * a make/unmake pair. Recursion is deliberate and bounded by depth. */
// NOLINTNEXTLINE(misc-no-recursion)
static uint64_t perft_helper(ZugPosition *pos, int depth)
{
    ZugMove moves[ZUG_MOVE_LIST_MAX];
    size_t count;
    uint64_t nodes;

    if (depth == 0) {
        return 1;
    }

    count = zug_move_gen(pos, moves, ZUG_MOVE_LIST_MAX);
    if (depth == 1) {
        nodes = 0;
        for (size_t i = 0; i < count; ++i) {
            if (zug_move_is_legal(pos, moves[i])) {
                ++nodes;
            }
        }
        return nodes;
    }

    nodes = 0;
    for (size_t i = 0; i < count; ++i) {
        ZugUndo undo;

        if (zug_move_is_legal(pos, moves[i])) {
            zug_position_make(pos, moves[i], &undo);
            nodes += perft_helper(pos, depth - 1);
            zug_position_unmake(pos, moves[i], &undo);
        }
    }
    return nodes;
}

uint64_t zug_perft(const ZugPosition *pos, int depth)
{
    ZugPosition working;

    assert(pos != NULL);
    assert(depth >= 0);

    working = *pos;
    return perft_helper(&working, depth);
}

void zug_perft_divide(const ZugPosition *pos, int depth,
                      ZugPerftDivideCallback callback, void *user)
{
    ZugPosition working;
    ZugMove moves[ZUG_MOVE_LIST_MAX];
    size_t count;

    assert(pos != NULL);
    assert(depth >= 1);
    assert(callback != NULL);

    if (depth < 1 || callback == NULL) {
        return;
    }

    working = *pos;
    count = zug_move_gen(&working, moves, ZUG_MOVE_LIST_MAX);

    for (size_t i = 0; i < count; ++i) {
        if (zug_move_is_legal(&working, moves[i])) {
            char name[ZUG_MOVE_NAME_SIZE];
            uint64_t sub_count;
            ZugUndo undo;
            int name_len;

            name_len = zug_move_name(moves[i], name, sizeof(name));
            assert(name_len >= 0);
            (void)name_len;

            zug_position_make(&working, moves[i], &undo);
            sub_count = perft_helper(&working, depth - 1);
            zug_position_unmake(&working, moves[i], &undo);

            if (callback(name, sub_count, user) != 0) {
                break;
            }
        }
    }
}
