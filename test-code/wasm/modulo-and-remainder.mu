// What is left of a division of integers: `%`, the modulo, of the division that truncates toward
// zero, whose result has the sign of the number that is divided, and `%%`, the remainder, of the
// division that rounds down, whose result has the sign of the divisor. A division by zero stops the
// program.

package modulo_and_remainder

// `%` has the sign of the left operand.

/// A constant that is worked out when the program is compiled, to -1.
NEGATIVE_MODULO :: -7 % 2

modulo :: proc(a: Int, b: Int) Int ->
    return a % b

modulo_i32 :: proc(a: Int, b: Int) Int ->
    return cast(Int)(int_to_i32(a) % int_to_i32(b))

modulo_i64 :: proc(a: Int, b: Int) Int ->
    return cast(Int)(cast(I64)a % cast(I64)b)

/// The number that is divided has every bit set.
modulo_u32 :: proc(b: Byte) Int ->
    all : U32 = 0xFFFF_FFFF
    return cast(Int)(all % cast(U32)b)

modulo_u64 :: proc(a: Int, b: Int) Int ->
    return cast(Int)(cast(U64)a % cast(U64)b)

modulo_constant :: proc() Int ->
    return NEGATIVE_MODULO

/// `%` binds like `*` and `/`: this is `a + (b % c)`.
add_of_modulo :: proc(a: Int, b: Int, c: Int) Int ->
    return a + b % c

/// From the left: this is `(a % b) * c`.
modulo_then_multiply :: proc(a: Int, b: Int, c: Int) Int ->
    return a % b * c

// `%%` has the sign of the right operand.

/// A constant that is worked out when the program is compiled, to 1.
FLOORED_REMAINDER :: -7 %% 2

remainder :: proc(a: Int, b: Int) Int ->
    return a %% b

remainder_i32 :: proc(a: Int, b: Int) Int ->
    return cast(Int)(int_to_i32(a) %% int_to_i32(b))

remainder_i64 :: proc(a: Int, b: Int) Int ->
    return cast(Int)(cast(I64)a %% cast(I64)b)

/// The number that is divided has every bit set.
remainder_u32 :: proc(b: Byte) Int ->
    all : U32 = 0xFFFF_FFFF
    return cast(Int)(all %% cast(U32)b)

remainder_u64 :: proc(a: Int, b: Int) Int ->
    return cast(Int)(cast(U64)a %% cast(U64)b)

remainder_constant :: proc() Int ->
    return FLOORED_REMAINDER

/// The index before `index` among `count` elements, which is the last one before the first.
previous_index :: proc(index: Int, count: Int) Int ->
    return (index - 1) %% count

/// Two remainders in one expression, and one inside another.
nested_remainder :: proc(a: Int, b: Int, c: Int) Int ->
    return a %% (b %% c) + (a %% c) %% b
