// The built-in procedures `try_..._to_c_...` make a value of a type of C of a number that is known
// only when the program runs, and say whether there is one. The exit code is the number of wrong
// results, 0.

package c_type_conversions

import foreign libc

foreign libc ->
    printf :: proc(format: C_Str, number: Int, expected: Int) Int -> ...
    puts :: proc(content: C_Str) Int -> ...
    abs :: proc(number: C_Int) C_Int -> ...
    sqrt :: proc(x: C_Double) C_Double -> ...
    sqrtf :: proc(x: C_Float) C_Float -> ...

LIMIT :: 1000

/// The largest `F32`, and the `F64` that follows it, which has no `C_Float`.
LARGEST : F64 : 340282346638528859811704183484516925440.0
ABOVE_LARGEST : F64 : 340282346638528897590636046441678635008.0

check :: proc(wrong: ^Int, number: Int, expected: Int) ->
    if number not= expected ->
        printf("result %lld is not %lld\n", number, expected)
        wrong^ += 1

/// Counts a result as wrong when `holds` is `false`.
expect :: proc(wrong: ^Int, holds: Bool, number: Int) ->
    if not holds ->
        printf("the result of check %lld is wrong, %lld\n", number, 0)
        wrong^ += 1

/// An `I64` that fits in a `C_Int` is checked to be the same, and one that does not to be 0.
check_i64 :: proc(wrong: ^Int, number: I64, fits: Bool) ->
    result, is_ok := try_i64_to_c_int(number)
    expect(wrong, is_ok == fits, 100)
    if fits ->
        check(wrong, cast(Int)result, cast(Int)number)
    else ->
        check(wrong, cast(Int)result, 0)

check_u64 :: proc(wrong: ^Int, number: U64, fits: Bool) ->
    result, is_ok := try_u64_to_c_uint(number)
    expect(wrong, is_ok == fits, 101)
    if fits ->
        expect(wrong, cast(U64)result == number, 102)
    else ->
        expect(wrong, result == 0, 103)

check_f64 :: proc(wrong: ^Int, number: F64, fits: Bool) ->
    result, is_ok := try_f64_to_c_float(number)
    expect(wrong, is_ok == fits, 104)
    if fits ->
        expect(wrong, cast(F32)result == cast(F32)number, 105)
    else ->
        expect(wrong, result == 0, 106)

main :: proc() Int ->
    wrong := 0

    // Integers of 64 bits fit when they are in the range of 32 bits.
    check_i64(%wrong, 0, true)
    check_i64(%wrong, -1, true)
    check_i64(%wrong, 2147483647, true)
    check_i64(%wrong, -2147483648, true)
    check_i64(%wrong, 2147483648, false)
    check_i64(%wrong, -2147483649, false)
    check_i64(%wrong, 4294967296, false)
    check_i64(%wrong, 9223372036854775807, false)
    check_i64(%wrong, -9223372036854775807, false)
    check_u64(%wrong, 0, true)
    check_u64(%wrong, 2147483648, true)
    check_u64(%wrong, 4294967295, true)
    check_u64(%wrong, 4294967296, false)
    check_u64(%wrong, 9223372036854775807, false)
    // The largest `U64`, whose highest bit is set.
    check_u64(%wrong, cast(U64)-1, false)

    // A float of 64 bits fits unless it is finite and further from zero than the largest float.
    zero : F64 = 0.0
    one : F64 = 1.0
    infinity := one / zero
    check_f64(%wrong, zero, true)
    check_f64(%wrong, -2.5, true)
    check_f64(%wrong, 0.1, true)
    check_f64(%wrong, LARGEST, true)
    check_f64(%wrong, zero - LARGEST, true)
    check_f64(%wrong, ABOVE_LARGEST, false)
    check_f64(%wrong, zero - ABOVE_LARGEST, false)
    check_f64(%wrong, 400000000000000000000000000000000000000.0, false)
    check_f64(%wrong, infinity, true)
    check_f64(%wrong, zero - infinity, true)
    // What is not a number is a `C_Float` that is not a number either, which equals nothing.
    not_a_number, is_not_a_number_ok := try_f64_to_c_float(zero / zero)
    expect(%wrong, is_not_a_number_ok and not_a_number not= not_a_number, 1)

    // Every number of the other types has a value of the type of C.
    single : F32 = 6.25
    float, is_float := try_f32_to_c_float(single)
    expect(%wrong, is_float and float == 6.25, 2)
    wide, is_wide := try_f32_to_c_double(single)
    expect(%wrong, is_wide and wide == 6.25, 3)
    double, is_double := try_f64_to_c_double(ABOVE_LARGEST)
    expect(%wrong, is_double and cast(F64)double == ABOVE_LARGEST, 4)
    small : I32 = -2147483648
    integer, is_integer := try_i32_to_c_int(small)
    expect(%wrong, is_integer, 5)
    check(%wrong, cast(Int)integer, -2147483648)
    large : U32 = 4294967295
    unsigned, is_unsigned := try_u32_to_c_uint(large)
    expect(%wrong, is_unsigned and unsigned == 4294967295, 6)

    // An untyped number is the number that the procedure takes, and the results are arguments of
    // procedures of C.
    thousand, is_thousand := try_i64_to_c_int(0 - LIMIT)
    expect(%wrong, is_thousand, 7)
    check(%wrong, cast(Int)abs(thousand), 1000)
    root, _ := try_f64_to_c_double(2.25)
    expect(%wrong, sqrt(root) == 1.5, 8)
    narrow, _ := try_f64_to_c_float(16.0)
    expect(%wrong, sqrtf(narrow) == 4, 9)
    _, is_small := try_u64_to_c_uint(LIMIT)
    expect(%wrong, is_small, 10)

    // A call can be a statement, and the values can be given to the same names in a loop.
    try_i32_to_c_int(small)
    total : C_Int = 0
    for i in 0..<5 ->
        value, is_ok := try_i64_to_c_int(cast(I64)i)
        if is_ok ->
            total += value
    check(%wrong, cast(Int)total, 10)

    if wrong == 0 ->
        puts("conversions to types of C: every result is right")
    return wrong
