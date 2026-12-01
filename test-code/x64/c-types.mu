// The types of C: `C_Int`, `C_UInt`, `C_Float` and `C_Double` are the `int`, `unsigned int`, `float`
// and `double` of C, so a function of the C library reads and writes them, also through a pointer
// and in an array, whose elements take the same bytes as in C. The exit code is the number of wrong
// results, 0.

package c_types

import foreign libc

foreign libc ->
    printf :: proc(format: C_Str, number: Int, expected: Int) Int -> ...
    puts :: proc(content: C_Str) Int -> ...
    sscanf :: proc(text: C_Str, format: C_Str, number: ^C_Int) C_Int -> ...
    atoi :: proc(text: C_Str) C_Int -> ...
    strtoul :: proc(text: C_Str, end: ^Int, base: C_Int) C_UInt -> ...
    memcpy :: proc(target: ^C_Float, source: ^C_Float, size: Int) -> ...
    sqrtf :: proc(x: C_Float) C_Float -> ...
    sqrt :: proc(x: C_Double) C_Double -> ...
    frexp :: proc(x: C_Double, exponent: ^C_Int) C_Double -> ...
    qsort :: proc(values: ^C_Int, count: Int, size: Int, compare: ^proc(^C_Int, ^C_Int) C_Int) -> ...

/// A struct whose fields C fills in through pointers.
Size :: struct ->
    width: C_Int
    height: C_Int

check :: proc(wrong: ^Int, number: Int, expected: Int) ->
    if number not= expected ->
        printf("result %lld is not %lld\n", number, expected)
        wrong^ += 1

/// Makes a `C_Int` of an `Int`, which fits in it.
c_int :: proc(number: Int) C_Int ->
    return cast(C_Int)int_to_i32(number)

/// C calls this to compare two elements of the array that `qsort` sorts.
ascending :: proc(first: ^C_Int, second: ^C_Int) C_Int ->
    return first^ - second^

/// A polymorphic procedure takes a type of C like any other.
last_of :: proc(values: []$T) T ->
    return values[length_of(values) - 1]

main :: proc() Int ->
    wrong := 0

    // C writes the 4 bytes of an `int`, and Mialu reads those 4 bytes.
    number : C_Int
    sscanf("-1", "%d", %number)
    check(%wrong, cast(Int)number, -1)

    // The elements of an array are next to each other, as in C, so writing one leaves the others.
    numbers := [3]C_Int { c_int(10), c_int(20), c_int(30) }
    sscanf("-7", "%d", %numbers[1])
    check(%wrong, cast(Int)numbers[0], 10)
    check(%wrong, cast(Int)numbers[1], -7)
    check(%wrong, cast(Int)numbers[2], 30)

    // C sorts the array where it is, and calls a procedure of the program with pointers into it.
    unsorted := [5]C_Int { c_int(4), c_int(-2), c_int(9), c_int(0), c_int(3) }
    qsort(%unsorted[0], length_of(unsorted), 4, ascending)
    check(%wrong, cast(Int)unsorted[0], -2)
    check(%wrong, cast(Int)unsorted[1], 0)
    check(%wrong, cast(Int)unsorted[2], 3)
    check(%wrong, cast(Int)unsorted[3], 4)
    check(%wrong, cast(Int)unsorted[4], 9)

    check(%wrong, cast(Int)atoi("-42"), -42)
    check(%wrong, cast(Int)(cast(U64)strtoul("4294967295", nil, c_int(10))), 4294967295)

    // Floats: 12 bytes are three floats of C.
    source := [3]C_Float { cast(C_Float)1.5, cast(C_Float)2.5, cast(C_Float)3.5 }
    target : [3]C_Float = [3]C_Float { .. = cast(C_Float)0.0 }
    memcpy(%target[0], %source[0], 12)
    check(%wrong, cast(Int)(target[0] + target[1] + target[2] == cast(C_Float)7.5), 1)
    check(%wrong, cast(Int)(sqrtf(cast(C_Float)9.0) == cast(C_Float)3.0), 1)
    check(%wrong, cast(Int)(sqrt(cast(C_Double)16.0) == cast(C_Double)4.0), 1)
    exponent : C_Int
    fraction := frexp(cast(C_Double)8.0, %exponent)
    check(%wrong, cast(Int)exponent, 4)
    check(%wrong, cast(Int)(fraction == cast(C_Double)0.5), 1)

    // A field of a struct is read as the 4 bytes that C writes.
    size := Size { width = c_int(0), height = c_int(0) }
    sscanf("640", "%d", %size.width)
    sscanf("-480", "%d", %size.height)
    check(%wrong, cast(Int)(size.width + size.height), 160)

    // A dynamic array, a range copy and a for statement go over elements of 4 bytes.
    grown := [dynamic]C_Int
    for i in 1..<=6 ->
        append(%grown, c_int(i))
    grown[0:2] = grown[4:6]
    total : C_Int
    for value in grown ->
        total += value
    check(%wrong, cast(Int)total, 29)
    check(%wrong, cast(Int)last_of(grown[:]), 6)

    allocated := make([]C_UInt, 4)
    allocated[3] = strtoul("3000000000", nil, c_int(10))
    check(%wrong, cast(Int)(cast(U64)allocated[3]), 3000000000)
    check(%wrong, cast(Int)(cast(U64)allocated[2]), 0)
    destroy(allocated)

    // The arithmetic is that of `I32` and `U32`: it wraps around.
    largest := atoi("2147483647")
    check(%wrong, cast(Int)(largest + c_int(1)), -2147483648)
    zero : C_UInt
    one := cast(C_UInt)'\x01'
    check(%wrong, cast(Int)(cast(U64)(zero - one)), 4294967295)

    if wrong == 0 ->
        puts("the types of C: every result is right")
    return wrong
