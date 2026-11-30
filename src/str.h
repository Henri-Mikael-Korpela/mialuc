#ifndef MIALU_H_STR
#define MIALU_H_STR

#include <stdbool.h>
#include <stddef.h>

#include <mialu/static_assert.h>

/**
 * A length-based view into text it does not own, so that no terminator is needed.
 */
typedef struct {
    char const *bytes;
    size_t length;
} Str;

// The size assumes 64-bit pointers, which are the only targets this project builds for.
STATIC_ASSERT(sizeof(Str) == 16, str_size_is_16_bytes);

/**
 * An empty `Str` whose `bytes` is NULL. It is how a function reports "no text", which is different
 * from an empty file, whose `Str` has a non-NULL `bytes` and a `length` of zero. This is a macro
 * because a compound literal cannot be a `static const` initializer in C99; it has no side effects
 * and uses no arguments.
 */
#define STR_EMPTY ((Str){.bytes = NULL, .length = 0})

/**
 * Returns whether `left` and `right` have the same length and the same bytes.
 */
bool str_equals(Str left, Str right);

/**
 * Makes a `Str` over `length` bytes at `bytes`. `bytes` may be NULL only when `length` is zero.
 */
Str str_make(char const *bytes, size_t length);

/**
 * Makes a `Str` over a string literal, without its terminator. It is a macro because `sizeof` must
 * see the literal itself, not a pointer to it. `literal` is used twice, but `sizeof` does not
 * evaluate its operand, so the literal is only read once.
 */
#define STR(literal) str_make((literal), sizeof(literal) - 1)

/**
 * A place in a text, counted from 1 like editors and compilers show it.
 */
typedef struct {
    size_t line;
    size_t column;
} Str_Position;

/**
 * Returns the line and column of the byte at `offset` in `source`. `offset` may be the length of
 * `source`, which is the position just after the last byte. Columns count bytes, not characters.
 */
Str_Position str_position_at(Str source, size_t offset);

/**
 * The place that was found last in a text, from which the next one is found, see
 * `str_position_move`. A cursor that is all zeros but for `line`, which is 1, is at the start of
 * any text.
 */
typedef struct {
    size_t offset;
    size_t line;
} Str_Cursor;

/**
 * Returns what `str_position_at` returns, and moves `cursor` to `offset`. Only the bytes between
 * the two places and the ones before `offset` on its line are looked at, so places that are close
 * to each other are found in a time that does not grow with the text.
 */
Str_Position str_position_move(Str source, Str_Cursor *cursor, size_t offset);

#endif // MIALU_H_STR
