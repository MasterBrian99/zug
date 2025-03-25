#ifndef ZUG_REPETITION_H
#define ZUG_REPETITION_H

/*
 * Repetition detection on Zobrist hashes.
 *
 * The history is a fixed-capacity, caller-owned stack of position
 * hashes (hashes[0] is the line's root). Occurrence counting uses a
 * direct-mapped occurrence index (O(1)) with an exact linear-scan
 * fallback on slot collision, so the API's observable behavior is
 * IDENTICAL to a plain scan: the index is a cache, never an
 * approximation. The module is independent of ZugPosition: it operates
 * on raw uint64_t hashes, so search can use it with any hashing
 * scheme.
 *
 * Index discipline. slot = key & (ZUG_HISTORY_INDEX_SLOTS - 1).
 * push claims a slot only when it is empty (count == 0) and
 * increments only when the slot already holds the key; pop decrements
 * only the popped entry's key and clears the slot at zero. Invariant
 * (holds by induction over push/pop for every LIFO usage sequence,
 * which is the stack contract): for every indexed key, the slot count
 * equals the true occurrence count in hashes[0..count). Under LIFO a
 * slot can become empty only after every entry pushed above the
 * holder's last occurrence has been popped, so no unindexed occurrence
 * of a colliding key can survive into a reclaimed slot; the exact
 * linear scan answers every unindexed key, so queries are always
 * correct. sizeof(ZugHistory) is about 40 KB (the index is
 * 2 * ZUG_HISTORY_MAX slots of 16 bytes); it remains a plain struct
 * that callers stack-allocate.
 *
 * Repetition identity is exactly (piece placement, side to move,
 * castling rights, en passant file), which is what the Zobrist hash
 * covers; the halfmove clock and fullmove number are NOT part of it.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Longest tracked line. Bounds the stack footprint; a full-game replay
 * tool (zug-replay) may raise or restructure this. */
enum {
    ZUG_HISTORY_MAX = 1024
};

/* Occurrence-index slot. count == 0 means the slot is empty (the
 * empty sentinel is the count, never the key: hash 0 is a legal
 * value). */
typedef struct ZugHistorySlot {
    uint64_t key;
    uint16_t count; /* 0 = empty */
} ZugHistorySlot;

/* Power of two, >= 2 * ZUG_HISTORY_MAX, so the masking slot = key &
 * (ZUG_HISTORY_INDEX_SLOTS - 1) covers the index exactly. */
enum {
    ZUG_HISTORY_INDEX_SLOTS = 2048
};

typedef struct ZugHistory {
    uint64_t hashes[ZUG_HISTORY_MAX]; /* hashes[0] is the line's root */
    size_t count;                     /* number of hashes stored       */
    ZugHistorySlot index[ZUG_HISTORY_INDEX_SLOTS];
} ZugHistory;

/* Reset to an empty history whose first entry is root_hash. Zeroes
 * the occurrence index and claims the root's slot. */
void zug_history_init(ZugHistory *history, uint64_t root_hash);

/* Append hash. Returns false (and leaves the history unchanged) if the
 * history is full; true otherwise. Indexes the hash: increments its
 * slot's count if the slot already holds it, claims an empty slot,
 * and otherwise (collision) leaves the hash unindexed (the exact
 * linear scan answers it). */
bool zug_history_push(ZugHistory *history, uint64_t hash);

/* Remove the most recent hash. Asserts the history is non-empty.
 * Decrements the popped entry's slot count (clearing the slot at
 * zero) when the entry is indexed; unindexed entries leave the index
 * untouched. */
void zug_history_pop(ZugHistory *history);

/* Number of stored entries equal to hash. O(1) via the occurrence
 * index when the hash's slot holds it; otherwise the exact O(count)
 * linear scan over hashes[0..count). The two paths always agree. */
size_t zug_history_occurrences(const ZugHistory *history, uint64_t hash);

/* True if hash occurs at least `times` in the history. times must be
 * >= 1 (asserted). For threefold repetition use times == 3 with the
 * current position's hash already pushed. */
bool zug_is_repetition(const ZugHistory *history, uint64_t hash, int times);

#ifdef __cplusplus
}
#endif

#endif
