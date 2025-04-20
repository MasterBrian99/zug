#include "zug/transposition.h"

#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

enum {
    KEY_OFFSET = 0,
    MOVE_OFFSET = 8,
    VALUE_OFFSET = 12,
    DEPTH_OFFSET = 16,
    FLAG_OFFSET = 18,
    GENERATION_OFFSET = 19,
    ENTRY_SIZE = 20,
};

static void store_u16(uint8_t *bytes, size_t offset, uint16_t value)
{
    bytes[offset] = (uint8_t)(value & UINT16_C(0xFF));
    bytes[offset + 1] = (uint8_t)(value >> 8);
}

static uint16_t load_u16(const uint8_t *bytes, size_t offset)
{
    return (uint16_t)((uint16_t)bytes[offset] |
                      (uint16_t)((uint16_t)bytes[offset + 1] << 8));
}

static void store_u32(uint8_t *bytes, size_t offset, uint32_t value)
{
    for (size_t i = 0; i < sizeof(value); ++i) {
        bytes[offset + i] = (uint8_t)(value >> (i * 8));
    }
}

static uint32_t load_u32(const uint8_t *bytes, size_t offset)
{
    uint32_t value = 0;

    for (size_t i = 0; i < sizeof(value); ++i) {
        value |= (uint32_t)bytes[offset + i] << (i * 8);
    }
    return value;
}

static void store_u64(uint8_t *bytes, size_t offset, uint64_t value)
{
    for (size_t i = 0; i < sizeof(value); ++i) {
        bytes[offset + i] = (uint8_t)(value >> (i * 8));
    }
}

static uint64_t load_u64(const uint8_t *bytes, size_t offset)
{
    uint64_t value = 0;

    for (size_t i = 0; i < sizeof(value); ++i) {
        value |= (uint64_t)bytes[offset + i] << (i * 8);
    }
    return value;
}

static void entry_clear(ZugTTPackedEntry *entry)
{
    assert(entry != NULL);
    memset(entry->bytes, 0, sizeof(entry->bytes));
}

static ZugTTEntry entry_decode(const ZugTTPackedEntry *entry)
{
    ZugTTEntry decoded;
    uint32_t value_bits;

    assert(entry != NULL);
    decoded.key = load_u64(entry->bytes, KEY_OFFSET);
    decoded.move = (ZugMove)load_u32(entry->bytes, MOVE_OFFSET);
    value_bits = load_u32(entry->bytes, VALUE_OFFSET);
    memcpy(&decoded.value, &value_bits, sizeof(decoded.value));
    decoded.depth = (int16_t)load_u16(entry->bytes, DEPTH_OFFSET);
    decoded.flag = entry->bytes[FLAG_OFFSET];
    decoded.generation = entry->bytes[GENERATION_OFFSET];
    return decoded;
}

static void entry_encode(ZugTTPackedEntry *entry, const ZugTTEntry *decoded)
{
    uint32_t value_bits;

    assert(entry != NULL);
    assert(decoded != NULL);
    store_u64(entry->bytes, KEY_OFFSET, decoded->key);
    store_u32(entry->bytes, MOVE_OFFSET, decoded->move);
    memcpy(&value_bits, &decoded->value, sizeof(value_bits));
    store_u32(entry->bytes, VALUE_OFFSET, value_bits);
    store_u16(entry->bytes, DEPTH_OFFSET, (uint16_t)decoded->depth);
    entry->bytes[FLAG_OFFSET] = decoded->flag;
    entry->bytes[GENERATION_OFFSET] = decoded->generation;
}

size_t zug_tt_entry_storage_size(void)
{
    return sizeof(ZugTTPackedEntry);
}

void zug_tt_init(ZugTranspositionTable *tt, ZugTTPackedEntry *entries,
                 size_t entry_count)
{
    assert(tt != NULL);
    assert(entries != NULL);
    assert(entry_count >= 1);
    assert((entry_count & (entry_count - 1)) == 0);

    for (size_t i = 0; i < entry_count; ++i) {
        entry_clear(&entries[i]);
    }
    tt->entries = entries;
    tt->mask = entry_count - 1;
    tt->generation = 0;
}

void zug_tt_clear(ZugTranspositionTable *tt)
{
    size_t entry_count;

    assert(tt != NULL);

    entry_count = tt->mask + 1;
    for (size_t i = 0; i < entry_count; ++i) {
        entry_clear(&tt->entries[i]);
    }
}

void zug_tt_new_generation(ZugTranspositionTable *tt)
{
    assert(tt != NULL);

    /* Wraps at 255 -> 0; accepted and documented. */
    ++tt->generation;
}

bool zug_tt_probe(const ZugTranspositionTable *tt, uint64_t hash,
                  ZugTTEntry *out)
{
    ZugTTEntry decoded;
    const ZugTTPackedEntry *slot;

    assert(tt != NULL);
    assert(out != NULL);

    slot = &tt->entries[hash & tt->mask];
    decoded = entry_decode(slot);
    if (decoded.flag == ZUG_TT_FLAG_NONE || decoded.key != hash) {
        return false;
    }
    *out = decoded;
    return true;
}

void zug_tt_store(ZugTranspositionTable *tt, uint64_t hash, ZugMove move,
                  int32_t value, int16_t depth, ZugTTFlag flag)
{
    ZugTTPackedEntry *slot;
    ZugTTEntry current;
    ZugTTEntry replacement;
    bool replace;

    assert(tt != NULL);
    assert(flag != ZUG_TT_FLAG_NONE);

    slot = &tt->entries[hash & tt->mask];
    current = entry_decode(slot);
    /* Four replacement cases:
     *   1. empty slot: always store;
     *   2. same position (same key): store iff depth >= stored depth;
     *   3. collision with a stale-generation entry: always store;
     *   4. collision with a fresh-generation entry: store iff
     *      depth >= stored depth. */
    if (current.flag == ZUG_TT_FLAG_NONE) {
        replace = true;
    } else if (current.key == hash) {
        replace = depth >= current.depth;
    } else if (current.generation != tt->generation) {
        replace = true;
    } else {
        replace = depth >= current.depth;
    }

    if (!replace) {
        return;
    }
    replacement.key = hash;
    replacement.move = move;
    replacement.value = value;
    replacement.depth = depth;
    replacement.flag = (uint8_t)flag;
    replacement.generation = tt->generation;
    entry_encode(slot, &replacement);
}

size_t zug_tt_used(const ZugTranspositionTable *tt)
{
    size_t used = 0;

    assert(tt != NULL);

    for (size_t i = 0; i <= tt->mask; ++i) {
        ZugTTEntry entry = entry_decode(&tt->entries[i]);

        if (entry.flag != ZUG_TT_FLAG_NONE) {
            ++used;
        }
    }
    return used;
}
