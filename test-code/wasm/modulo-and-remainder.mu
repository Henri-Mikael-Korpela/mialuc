// What is left of a division of integers: `mod`, the modulo, of the division that truncates toward
// zero, whose result has the sign of the number that is divided. A division by zero stops the
// program.

package modulo_and_remainder

// `mod` has the sign of the left operand.

/// A constant that is worked out when the program is compiled, to -1.
NEGATIVE_MODULO :: -7 mod 2

modulo :: proc(a: Int, b: Int) Int ->
    return a mod b

modulo_i32 :: proc(a: Int, b: Int) Int ->
    return cast(Int)(int_to_i32(a) mod int_to_i32(b))

modulo_i64 :: proc(a: Int, b: Int) Int ->
    return cast(Int)(cast(I64)a mod cast(I64)b)

/// The number that is divided has every bit set.
modulo_u32 :: proc(b: Byte) Int ->
    all : U32 = 0xFFFF_FFFF
    return cast(Int)(all mod cast(U32)b)

modulo_u64 :: proc(a: Int, b: Int) Int ->
    return cast(Int)(cast(U64)a mod cast(U64)b)

modulo_constant :: proc() Int ->
    return NEGATIVE_MODULO

/// `mod` binds like `*` and `/`: this is `a + (b mod c)`.
add_of_modulo :: proc(a: Int, b: Int, c: Int) Int ->
    return a + b mod c

/// From the left: this is `(a mod b) * c`.
modulo_then_multiply :: proc(a: Int, b: Int, c: Int) Int ->
    return a mod b * c
