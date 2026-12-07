// Untyped numbers become the types of C: an integer literal, such as `3`, is a `C_Int`, a `C_UInt`,
// a `C_Float` or a `C_Double` where one is wanted and it is in the range of that type, and a float
// literal, such as `2.0`, is a `C_Float` or a `C_Double`, or a `C_Int` or a `C_UInt` when it has no
// fraction. Untyped constants do the same. The exit code is the number of wrong results, 0.

package c_type_literals

import foreign libc

foreign libc ->
    printf :: proc(format: C_Str, number: Int, expected: Int) Int -> ...
    puts :: proc(content: C_Str) Int -> ...
    abs :: proc(number: C_Int) C_Int -> ...
    sqrtf :: proc(x: C_Float) C_Float -> ...
    pow :: proc(base: C_Double, exponent: C_Double) C_Double -> ...
    strtoul :: proc(text: C_Str, end: ^Int, base: C_Int) C_UInt -> ...

/// Untyped constants, which have no type of their own.
WIDTH :: 640
HALF :: 0.5
WHOLE :: 480.0

/// Typed constants of the types of C, from either kind of number.
LOWEST : C_Int : -2147483648
HIGHEST : C_UInt : 4294967295.0
SCALE : C_Float : 4
RATIO : C_Double : 1.25
AREA :: LOWEST + 2147483647 + 1.0

Window :: struct ->
    width: C_Int
    height: C_Int
    flags: C_UInt
    scale: C_Float
    ratio: C_Double

check :: proc(wrong: ^Int, number: Int, expected: Int) ->
    if number not= expected ->
        printf("result %lld is not %lld\n", number, expected)
        wrong^ += 1

/// Counts a result as wrong when `holds` is `false`.
expect :: proc(wrong: ^Int, holds: Bool, line: Int) ->
    if not holds ->
        printf("the result of check %lld is wrong, %lld\n", line, 0)
        wrong^ += 1

/// A literal is a value that is returned.
default_width :: proc() C_Int ->
    return 800.0

kind_of :: proc(code: C_Int) Int ->
    match code ->
        case 0 ->
            return 10
        case 1.0 ->
            return 20
        case 2..<=5.0 ->
            return 30
        case ->
            return 40

first_of :: proc(first: $T, second: T) T ->
    return first

main :: proc() Int ->
    wrong := 0

    // Integer literals, and float literals with no fraction, are integers of C.
    count : C_Int = 42
    check(@wrong, cast(Int)count, 42)
    count = -7.0
    check(@wrong, cast(Int)count, -7)
    count += 10
    count *= 2.0
    check(@wrong, cast(Int)count, 6)
    check(@wrong, cast(Int)(count mod 4.0), 2)
    check(@wrong, cast(Int)(count & 3.0 | 8), 10)
    check(@wrong, cast(Int)LOWEST, -2147483648)
    mask : C_UInt = 4294967295
    check(@wrong, cast(Int)(cast(U64)mask), 4294967295)
    expect(@wrong, mask == HIGHEST, 1)
    check(@wrong, cast(Int)AREA, 0)

    // Integer and float literals are floats of C, and an integer is rounded as a float is.
    weight : C_Float = 3
    expect(@wrong, weight == 3.0, 2)
    weight += 0.25
    expect(@wrong, 3.25 == weight and weight > 3 and 4 > weight, 3)
    large : C_Float = 16777217
    expect(@wrong, large == 16777216, 4)
    expect(@wrong, SCALE * HALF == 2, 5)
    precise : C_Double = 16777217
    check(@wrong, cast(Int)precise, 16777217)
    expect(@wrong, RATIO + HALF == 1.75, 6)

    // Literals are arguments of procedures of C, and values that are returned.
    check(@wrong, cast(Int)abs(-5.0), 5)
    expect(@wrong, sqrtf(16) == 4, 7)
    expect(@wrong, pow(2, 10.0) == 1024, 8)
    check(@wrong, cast(Int)(cast(U64)strtoul("ff", nil, 16.0)), 255)
    check(@wrong, cast(Int)default_width(), 800)

    // Fields of structs, elements of arrays and dynamic arrays.
    window := Window { width = WIDTH, height = WHOLE, flags = 3.0, scale = HALF, ratio = 2 }
    check(@wrong, cast(Int)(window.width + window.height), 1120)
    check(@wrong, cast(Int)(cast(U64)window.flags), 3)
    expect(@wrong, window.scale == 0.5 and window.ratio == 2.0, 9)
    values := [4]C_Int { 1, 2.0, WIDTH, 4 }
    values[1] += 5
    check(@wrong, cast(Int)(values[0] + values[1] + values[2] + values[3]), 652)
    filled : [3]C_Float = [3]C_Float { .. = 2 }
    expect(@wrong, filled[0] + filled[2] == 4.0, 10)
    samples := [dynamic]C_Double
    append(@samples, 1, 2.5, HALF)
    total : C_Double = 0
    for sample in samples ->
        total += sample
    expect(@wrong, total == 4, 11)

    // A pattern of a match is a literal of either kind.
    check(@wrong, kind_of(0.0) + kind_of(1) + kind_of(3.0) + kind_of(6), 100)

    // A type parameter that an argument of a type of C says takes literals for the others.
    check(@wrong, cast(Int)first_of(count, 1.0), 6)
    check(@wrong, cast(Int)first_of(7, count), 7)

    if wrong == 0 ->
        puts("untyped numbers as types of C: every result is right")
    return wrong
