// What is left of a division of integers: `mod`, the modulo, of the division that truncates toward
// zero, whose result has the sign of the number that is divided. The exit code of the program is the
// number of results that are wrong, 0.

package modulo_and_remainder

import foreign libc

foreign libc ->
    printf :: proc(format: C_Str, number: Int) Int -> ...
    puts :: proc(content: C_Str) Int -> ...

/// Prints a line with the number, and counts it as wrong when it is not what was expected.
check :: proc(format: C_Str, number: Int, expected: Int) Int ->
    printf(format, number)
    if number == expected ->
        puts("")
        return 0
    puts(" (wrong)")
    return 1

// `mod` has the sign of the left operand.

/// A constant that is worked out when the program is compiled, to -1.
NEGATIVE_MODULO :: -7 mod 2

modulo :: proc(a: Int, b: Int) Int ->
    return a mod b

modulo_i32 :: proc(a: I32, b: I32) Int ->
    return cast(Int)(a mod b)

modulo_i64 :: proc(a: I64, b: I64) Int ->
    return cast(Int)(a mod b)

modulo_u32 :: proc(a: U32, b: U32) Int ->
    return cast(Int)(a mod b)

modulo_u64 :: proc(a: U64, b: U64) Int ->
    return cast(Int)(a mod b)

/// `mod` binds like `*` and `/`: this is `a + (b mod c)`.
add_of_modulo :: proc(a: Int, b: Int, c: Int) Int ->
    return a + b mod c

/// From the left: this is `(a mod b) * c`.
modulo_then_multiply :: proc(a: Int, b: Int, c: Int) Int ->
    return a mod b * c

/// 1 when the quotient and the modulo make the number again for every pair from -20 to 20.
is_identity_held :: proc() Int ->
    for a in -20..<=20 ->
        for b in -20..<=20 ->
            if b == 0 ->
                continue
            if a / b * b + a mod b not= a ->
                return 0
    return 1

check_modulo :: proc() Int ->
    wrong := 0
    wrong += check("7 mod 3 is %lld", modulo(7, 3), 1)
    wrong += check("-7 mod 3 is %lld", modulo(-7, 3), -1)
    wrong += check("7 mod -3 is %lld", modulo(7, -3), 1)
    wrong += check("-7 mod -3 is %lld", modulo(-7, -3), -1)
    wrong += check("6 mod 3 is %lld", modulo(6, 3), 0)
    wrong += check("5 mod -1 is %lld", modulo(5, -1), 0)
    wrong += check("the smallest Int mod -1 is %lld", modulo(-9223372036854775807 - 1, -1), 0)
    wrong += check("the I32 -7 mod 3 is %lld", modulo_i32(-7, 3), -1)
    wrong += check("the smallest I32 mod -1 is %lld", modulo_i32(-2147483648, -1), 0)
    wrong += check("the I64 -9 mod 4 is %lld", modulo_i64(-9, 4), -1)
    wrong += check("the smallest I64 mod -1 is %lld", modulo_i64(-9223372036854775807 - 1, -1), 0)
    wrong += check("the U32 0xFFFFFFFF mod 10 is %lld", modulo_u32(0xFFFF_FFFF, 10), 5)
    wrong += check("the U32 7 mod 0xFFFFFFFF is %lld", modulo_u32(7, 0xFFFF_FFFF), 7)
    wrong += check("the largest U64 mod 10 is %lld", modulo_u64(cast(U64)(0 - 1), 10), 5)
    wrong += check("the constant -7 mod 2 is %lld", NEGATIVE_MODULO, -1)
    wrong += check("10 + 7 mod 4 is %lld", add_of_modulo(10, 7, 4), 13)
    wrong += check("7 mod 4 * 3 is %lld", modulo_then_multiply(7, 4, 3), 9)
    wrong += check("a / b * b + a mod b is a: %lld", is_identity_held(), 1)
    return wrong

main :: proc() Int ->
    wrong := 0
    wrong += check_modulo()
    return wrong
