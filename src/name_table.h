/**
 * A table that finds what a name stands for in a time that does not grow with the number of names,
 * which the searches for a definition by its name use: a program has thousands of them, and each
 * use of a name is looked up. It is a hash table with open addressing in memory that the caller
 * gives, so that it needs no allocation.
 *
 * The names are views of text that has to live as long as the table.
 */
#ifndef MIALU_H_NAME_TABLE
#define MIALU_H_NAME_TABLE

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <mialu/array_slice.h>
#include <mialu/str.h>

/**
 * A place of the table: empty when `name.bytes` is NULL, and otherwise a name with the two numbers
 * that it was added with, whose meaning is the caller's.
 */
typedef struct {
    Str name;
    uint32_t value;
    uint32_t position;
} Name_Table_Entry;

/**
 * A table, which `name_table_make` makes. `capacity` is a power of two, or zero for a table that
 * has no memory, which has no names.
 */
typedef struct {
    Name_Table_Entry *entries;
    size_t capacity;
} Name_Table;

/**
 * Returns how many entries a table of `name_count` names takes: the smallest power of two that
 * leaves half of them empty and at least one, which keeps the searches short.
 */
size_t name_table_capacity(size_t name_count);

/**
 * Makes an empty table for `name_count` names at most, in `entry_buffer`, which holds at least
 * `name_table_capacity(name_count)` `Name_Table_Entry` elements.
 */
Name_Table name_table_make(Array_Slice entry_buffer, size_t name_count);

/**
 * Adds `name` with `value` and `position` to `table`. A name that the table has already keeps what
 * it was added with first.
 */
void name_table_add(Name_Table *table, Str name, uint32_t value, uint32_t position);

/**
 * Returns the entry of `name` in `table`, or NULL when the table does not have it.
 */
Name_Table_Entry const *name_table_find(Name_Table table, Str name);

#endif // MIALU_H_NAME_TABLE
