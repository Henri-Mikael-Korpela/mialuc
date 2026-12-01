// C writes an `int` or a `float` through a pointer as 4 bytes, and a number of 32 bits that is
// not of C, an `I32` or an `F32`, takes 8 bytes in memory: the 4 bytes that C wrote are the number,
// and what is in the other 4 is not. So only the 4 bytes are read, with the sign of an `I32`
// filled in, wherever the number is: a variable, a field of a struct, an element of an array or
// what a pointer points to. The exit code is the number of wrong results, 0.

package c_writes_4_bytes

import foreign libc

foreign libc ->
    printf :: proc(format: C_Str, number: Int, expected: Int) Int -> ...
    sscanf :: proc(text: C_Str, format: C_Str, number: ^I32) I32 -> ...
    frexp :: proc(x: F64, exponent: ^I32) F64 -> ...
    modff :: proc(x: F32, whole: ^F32) F32 -> ...

/// A struct whose fields C fills in through pointers.
Size :: struct ->
    width: I32
    height: I32
    scale: F32

check :: proc(wrong: ^Int, number: Int, expected: Int) ->
    if number not= expected ->
        printf("result %lld is not %lld\n", number, expected)
        wrong^ += 1

/// Reads the number that a pointer points to, which C wrote.
read_through :: proc(number: ^I32) Int ->
    return cast(Int)number^

main :: proc() Int ->
    wrong := 0

    // The upper half of the variable is zero, which a number that is not negative leaves as it is
    // and a negative one does not, since C does not extend the sign.
    number : I32 = 0
    sscanf("-1", "%d", %number)
    check(%wrong, cast(Int)number, -1)
    check(%wrong, read_through(%number), -1)

    // The upper half is the sign of the number that was there, which C does not change.
    exponent : I32 = -1
    mantissa := frexp(8.0, %exponent)
    check(%wrong, cast(Int)exponent, 4)
    if mantissa not= 0.5 ->
        wrong += 1

    positive : I32 = -1
    sscanf("300", "%d", %positive)
    check(%wrong, cast(Int)positive, 300)
    if positive < 0 or positive > 300 ->
        wrong += 1

    // A number of 32 bits in the field of a struct and in an element of an array.
    size := Size { width = -1, height = -1, scale = 1.0 }
    sscanf("640", "%d", %size.width)
    frexp(1024.0, %size.height)
    fraction := modff(3.25, %size.scale)
    check(%wrong, cast(Int)size.width, 640)
    check(%wrong, cast(Int)size.height, 11)
    if size.scale not= 3.0 or fraction not= 0.25 ->
        wrong += 1

    numbers := [3]I32 { -5, -1, -9 }
    sscanf("7", "%d", %numbers[1])
    check(%wrong, cast(Int)numbers[0], -5)
    check(%wrong, cast(Int)numbers[1], 7)
    check(%wrong, cast(Int)numbers[2], -9)

    // An `F32` that C wrote is the number, and not the number and the bits that were there.
    whole : F32 = -2.5
    modff(-7.75, %whole)
    if whole not= -7.0 ->
        wrong += 1

    return wrong
