#ifndef ZUG_TRANSPOSITION_H
#define ZUG_TRANSPOSITION_H

/*
 * Fixed-size, hash-indexed transposition table.
 *
 * The table maps the 64-bit Zobrist position hash (zug/hash.h) to a
 * compact entry: full key, best move, value, depth, bound flag, and
 * generation. The slot index is derived from the hash's low bits; the
 * full key is stored and verified on probe, so collisions (two hashes
 * sharing low bits) are detected, not silently trusted.
 *
 * The entry array is CALLER-OWNED: zug_tt_init binds the table to
 * caller-provided packed storage and the module never allocates and holds
 * no global state — the same ownership model as ZugHistory.
 * Tests use static arrays; frontends may heap-allocate once at startup.
 * entry_count must be a power of two (asserted) so that `hash & mask`
 * covers the table exactly.
 *
 * Replacement is depth- and generation-preferred: deeper-or-equal
 * results replace shallower ones, and
 * entries stored under an older generation are always replaceable, so
 * a new search generation reclaims the table without an explicit
 * clear. The generation counter is a uint8_t and wraps at 255 -> 0
 * (documented, accepted).
 *
 * The value/move/flag/depth fields are opaque payloads for now: the
 * table stores exactly what it is given and returns exactly what it
 * stored. Search gives them meaning later.
 *
 * The empty sentinel is flag == ZUG_TT_FLAG_NONE — NEVER key == 0,
 * which is a legal hash value.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "zug/move.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Bound type of a stored value. The semantics belong to search. */
typedef enum {
    ZUG_TT_FLAG_NONE = 0,  /* empty slot; never returned by probe */
    ZUG_TT_FLAG_EXACT = 1, /* value is the exact result */
    ZUG_TT_FLAG_LOWER = 2, /* value is a lower bound (fail-high) */
    ZUG_TT_FLAG_UPPER = 3  /* value is an upper bound (fail-low) */
} ZugTTFlag;

/* Decoded logical transposition entry. The backing slot is packed, but
 * probe returns this representation so callers do not depend on storage
 * details. */
typedef struct ZugTTEntry {
    uint64_t key;       /* position hash (zug/hash.h Zobrist) */
    ZugMove move;       /* best move, or ZUG_MOVE_NONE */
    int32_t value;      /* stored score */
    int16_t depth;      /* search depth of the stored result */
    uint8_t flag;       /* ZugTTFlag */
    uint8_t generation; /* table generation at store time */
} ZugTTEntry;

/* Packed caller-owned storage. Each slot is exactly 20 bytes: the full
 * key plus a packed payload. The representation is opaque to callers. */
typedef struct ZugTTPackedEntry {
    uint8_t bytes[20];
} ZugTTPackedEntry;

_Static_assert(sizeof(ZugTTPackedEntry) == 20,
               "packed transposition entry must be 20 bytes");

/* Fixed-size, hash-indexed transposition table. The packed entry array is
 * caller-owned (no allocation, no global state). */
typedef struct ZugTranspositionTable {
    ZugTTPackedEntry *entries; /* caller-owned, entry_count elements */
    size_t mask;               /* entry_count - 1; power-of-two count */
    uint8_t generation;        /* current age counter */
} ZugTranspositionTable;

/* Return the packed storage size used for one table slot. */
size_t zug_tt_entry_storage_size(void);

/* Bind tt to caller storage. entry_count must be a power of two and
 * >= 1 (asserted). All entries start empty; generation starts at 0. */
void zug_tt_init(ZugTranspositionTable *tt, ZugTTPackedEntry *entries,
                 size_t entry_count);

/* Empty every entry. The generation is unchanged. */
void zug_tt_clear(ZugTranspositionTable *tt);

/* Start a new search generation: entries stored under an older
 * generation become replaceable regardless of depth. The counter
 * wraps at 255 -> 0 (documented, accepted). */
void zug_tt_new_generation(ZugTranspositionTable *tt);

/* Look up hash. On a hit, copies the entry to *out and returns true.
 * On a miss, returns false and leaves *out unspecified. */
bool zug_tt_probe(const ZugTranspositionTable *tt, uint64_t hash,
                  ZugTTEntry *out);

/* Store a result for hash under the replacement scheme: an empty
 * slot stores; same-key replaces iff depth >= stored depth; a
 * collision with a stale-generation entry always stores; a collision
 * with a fresh entry replaces iff depth >= stored depth. flag must
 * not be ZUG_TT_FLAG_NONE (asserted); move may be ZUG_MOVE_NONE.
 * The stored entry's generation is tt->generation. */
void zug_tt_store(ZugTranspositionTable *tt, uint64_t hash, ZugMove move,
                  int32_t value, int16_t depth, ZugTTFlag flag);

/* Number of non-empty entries. O(entry_count) linear scan — an
 * inspection helper for tests and diagnostics, not for hot paths. */
size_t zug_tt_used(const ZugTranspositionTable *tt);

#ifdef __cplusplus
}
#endif

#endif
