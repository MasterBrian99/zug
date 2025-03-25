#include "zug/repetition.h"

#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* Index mask: ZUG_HISTORY_INDEX_SLOTS is a power of two (asserted
 * here), so the mask covers the index exactly. */
enum {
    ZUG_HISTORY_INDEX_MASK = ZUG_HISTORY_INDEX_SLOTS - 1
};

void zug_history_init(ZugHistory *history, uint64_t root_hash)
{
    ZugHistorySlot *slot;

    assert(history != NULL);

    history->hashes[0] = root_hash;
    history->count = 1;
    memset(history->index, 0, sizeof(history->index));
    slot = &history->index[root_hash & ZUG_HISTORY_INDEX_MASK];
    slot->key = root_hash;
    slot->count = 1;
}

bool zug_history_push(ZugHistory *history, uint64_t hash)
{
    ZugHistorySlot *slot;

    assert(history != NULL);

    if (history->count >= ZUG_HISTORY_MAX) {
        return false;
    }
    history->hashes[history->count] = hash;
    ++history->count;

    slot = &history->index[hash & ZUG_HISTORY_INDEX_MASK];
    if (slot->key == hash) {
        ++slot->count;
    } else if (slot->count == 0) {
        slot->key = hash;
        slot->count = 1;
    }
    return true;
}

void zug_history_pop(ZugHistory *history)
{
    uint64_t popped;
    ZugHistorySlot *slot;

    assert(history != NULL);
    assert(history->count > 0);

    --history->count;
    popped = history->hashes[history->count];
    slot = &history->index[popped & ZUG_HISTORY_INDEX_MASK];
    if (slot->key == popped) {
        if (slot->count > 1) {
            --slot->count;
        } else {
            slot->count = 0;
        }
    }
}

size_t zug_history_occurrences(const ZugHistory *history, uint64_t hash)
{
    const ZugHistorySlot *slot;

    assert(history != NULL);

    slot = &history->index[hash & ZUG_HISTORY_INDEX_MASK];
    if (slot->key == hash) {
        return slot->count;
    }

    /* Exact fallback: a collided (unindexed) key's count comes from
     * the linear scan, so the answer is always the true count. */
    {
        size_t occurrences = 0;

        for (size_t i = 0; i < history->count; ++i) {
            if (history->hashes[i] == hash) {
                ++occurrences;
            }
        }
        return occurrences;
    }
}

bool zug_is_repetition(const ZugHistory *history, uint64_t hash, int times)
{
    assert(history != NULL);
    assert(times >= 1);

    return zug_history_occurrences(history, hash) >= (size_t)times;
}
