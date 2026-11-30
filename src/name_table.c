#include <assert.h>
#include <iso646.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <mialu/name_table.h>

// The start and the factor of the 64-bit FNV-1a hash.
static uint64_t const NAME_TABLE_HASH_START = 14695981039346656037u;
static uint64_t const NAME_TABLE_HASH_FACTOR = 1099511628211u;

static size_t name_table_place(Name_Table table, Str name);

size_t name_table_capacity(size_t name_count) {
    // Each step doubles the capacity, so there are fewer steps than a size has bits.
    size_t capacity = 1;
    for (size_t i = 0; i < 8 * sizeof(size_t) && capacity < 2 * name_count + 1; i += 1) {
        capacity *= 2;
    }
    assert(capacity > name_count);
    return capacity;
}

Name_Table name_table_make(Array_Slice entry_buffer, size_t name_count) {
    size_t capacity = name_table_capacity(name_count);
    assert(entry_buffer.elements != NULL);
    assert(entry_buffer.length >= capacity);

    Name_Table table = {.entries = entry_buffer.elements, .capacity = capacity};
    for (size_t i = 0; i < capacity; i += 1) {
        table.entries[i] = (Name_Table_Entry){.name = STR_EMPTY, .value = 0, .position = 0};
    }
    return table;
}

void name_table_add(Name_Table *table, Str name, uint32_t value, uint32_t position) {
    assert(table != NULL);
    assert(name.bytes != NULL);

    size_t place = name_table_place(*table, name);
    if (table->entries[place].name.bytes == NULL) {
        table->entries[place] =
            (Name_Table_Entry){.name = name, .value = value, .position = position};
    }
}

Name_Table_Entry const *name_table_find(Name_Table table, Str name) {
    assert(name.bytes != NULL);

    if (table.capacity == 0) {
        return NULL;
    }
    size_t place = name_table_place(table, name);
    if (table.entries[place].name.bytes == NULL) {
        return NULL;
    }
    return &table.entries[place];
}

/**
 * Returns the place of `name` in `table`: the entry that has it, or the empty one that it goes in.
 * A name is looked for from the place of its hash on, one entry after the other, and a table always
 * has an empty entry, see `name_table_capacity`.
 */
static size_t name_table_place(Name_Table table, Str name) {
    assert(table.entries != NULL);
    assert(table.capacity > 0);

    uint64_t hash = NAME_TABLE_HASH_START;
    for (size_t i = 0; i < name.length; i += 1) {
        hash = (hash ^ (uint8_t)name.bytes[i]) * NAME_TABLE_HASH_FACTOR;
    }
    size_t mask = table.capacity - 1;
    size_t place = (size_t)hash & mask;
    for (size_t i = 0; i < table.capacity; i += 1) {
        if (table.entries[place].name.bytes == NULL ||
            str_equals(table.entries[place].name, name)) {
            return place;
        }
        place = (place + 1) & mask;
    }
    // More names were added than the table was made for.
    assert(false);
    return 0;
}
