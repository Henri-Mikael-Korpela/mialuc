// What is left of a division of integers: `%`, the modulo, of the division that truncates toward
// zero, whose result has the sign of the number that is divided, and `%%`, the remainder, of the
// division that rounds down, whose result has the sign of the divisor. The exit code of the program is the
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

// `%` has the sign of the left operand.

/// A constant that is worked out when the program is compiled, to -1.
NEGATIVE_MODULO :: -7 % 2

modulo :: proc(a: Int, b: Int) Int ->
    return a % b

modulo_i32 :: proc(a: I32, b: I32) Int ->
    return cast(Int)(a % b)

modulo_i64 :: proc(a: I64, b: I64) Int ->
    return cast(Int)(a % b)

modulo_u32 :: proc(a: U32, b: U32) Int ->
    return cast(Int)(a % b)

modulo_u64 :: proc(a: U64, b: U64) Int ->
    return cast(Int)(a % b)

/// `%` binds like `*` and `/`: this is `a + (b % c)`.
add_of_modulo :: proc(a: Int, b: Int, c: Int) Int ->
    return a + b % c

/// From the left: this is `(a % b) * c`.
modulo_then_multiply :: proc(a: Int, b: Int, c: Int) Int ->
    return a % b * c

/// 1 when the quotient and the modulo make the number again for every pair from -20 to 20.
is_identity_held :: proc() Int ->
    for a in -20..<=20 ->
        for b in -20..<=20 ->
            if b == 0 ->
                continue
            if a / b * b + a % b not= a ->
                return 0
    return 1

check_modulo :: proc() Int ->
    wrong := 0
    wrong += check("7 modulo 3 is %lld", modulo(7, 3), 1)
    wrong += check("-7 modulo 3 is %lld", modulo(-7, 3), -1)
    wrong += check("7 modulo -3 is %lld", modulo(7, -3), 1)
    wrong += check("-7 modulo -3 is %lld", modulo(-7, -3), -1)
    wrong += check("6 modulo 3 is %lld", modulo(6, 3), 0)
    wrong += check("5 modulo -1 is %lld", modulo(5, -1), 0)
    wrong += check("the smallest Int modulo -1 is %lld", modulo(-9223372036854775807 - 1, -1), 0)
    wrong += check("the I32 -7 modulo 3 is %lld", modulo_i32(-7, 3), -1)
    wrong += check("the smallest I32 modulo -1 is %lld", modulo_i32(-2147483648, -1), 0)
    wrong += check("the I64 -9 modulo 4 is %lld", modulo_i64(-9, 4), -1)
    wrong += check("the smallest I64 modulo -1 is %lld", modulo_i64(-9223372036854775807 - 1, -1), 0)
    wrong += check("the U32 0xFFFFFFFF modulo 10 is %lld", modulo_u32(0xFFFF_FFFF, 10), 5)
    wrong += check("the U32 7 modulo 0xFFFFFFFF is %lld", modulo_u32(7, 0xFFFF_FFFF), 7)
    wrong += check("the largest U64 modulo 10 is %lld", modulo_u64(cast(U64)(0 - 1), 10), 5)
    wrong += check("the constant -7 modulo 2 is %lld", NEGATIVE_MODULO, -1)
    wrong += check("10 + 7 modulo 4 is %lld", add_of_modulo(10, 7, 4), 13)
    wrong += check("7 modulo 4 * 3 is %lld", modulo_then_multiply(7, 4, 3), 9)
    wrong += check("a / b * b + a modulo b is a: %lld", is_identity_held(), 1)
    return wrong

// `%%` has the sign of the right operand.

/// A constant that is worked out when the program is compiled, to 1.
FLOORED_REMAINDER :: -7 %% 2

remainder :: proc(a: Int, b: Int) Int ->
    return a %% b

remainder_i32 :: proc(a: I32, b: I32) Int ->
    return cast(Int)(a %% b)

remainder_i64 :: proc(a: I64, b: I64) Int ->
    return cast(Int)(a %% b)

remainder_u32 :: proc(a: U32, b: U32) Int ->
    return cast(Int)(a %% b)

remainder_u64 :: proc(a: U64, b: U64) Int ->
    return cast(Int)(a %% b)

/// The index before `index` among `count` elements, which is the last one before the first.
previous_index :: proc(index: Int, count: Int) Int ->
    return (index - 1) %% count

/// 1 when, for every pair from -20 to 20, the remainder is the modulo with the divisor added to it
/// when their signs differ, and has the sign of the divisor.
is_remainder_floored :: proc() Int ->
    for a in -20..<=20 ->
        for b in -20..<=20 ->
            if b == 0 ->
                continue
            wanted := a % b
            if wanted not= 0 and (wanted < 0) not= (b < 0) ->
                wanted += b
            result := a %% b
            if result not= wanted or (result not= 0 and (result < 0) not= (b < 0)) ->
                return 0
    return 1

check_remainder :: proc() Int ->
    wrong := 0
    wrong += check("7 remainder 3 is %lld", remainder(7, 3), 1)
    wrong += check("-7 remainder 3 is %lld", remainder(-7, 3), 2)
    wrong += check("7 remainder -3 is %lld", remainder(7, -3), -2)
    wrong += check("-7 remainder -3 is %lld", remainder(-7, -3), -1)
    wrong += check("-6 remainder 3 is %lld", remainder(-6, 3), 0)
    wrong += check("the smallest Int remainder -1 is %lld", remainder(-9223372036854775807 - 1, -1), 0)
    wrong += check("the smallest Int remainder 3 is %lld", remainder(-9223372036854775807 - 1, 3), 1)
    wrong += check("the I32 -7 remainder 3 is %lld", remainder_i32(-7, 3), 2)
    wrong += check("the I32 7 remainder -3 is %lld", remainder_i32(7, -3), -2)
    wrong += check("the smallest I32 remainder -1 is %lld", remainder_i32(-2147483648, -1), 0)
    wrong += check("the I64 -9 remainder 4 is %lld", remainder_i64(-9, 4), 3)
    wrong += check("the U32 0xFFFFFFFF remainder 10 is %lld", remainder_u32(0xFFFF_FFFF, 10), 5)
    wrong += check("the largest U64 remainder 10 is %lld", remainder_u64(cast(U64)(0 - 1), 10), 5)
    wrong += check("the constant -7 remainder 2 is %lld", FLOORED_REMAINDER, 1)
    wrong += check("the index before 0 of 5 is %lld", previous_index(0, 5), 4)
    wrong += check("remainder is modulo rounded down: %lld", is_remainder_floored(), 1)
    return wrong

main :: proc() Int ->
    wrong := 0
    wrong += check_modulo()
    wrong += check_remainder()
    return wrong
