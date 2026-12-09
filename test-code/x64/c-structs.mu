// C structs by value: a struct that a foreign procedure takes or returns by value has the layout of
// C, which the compiler infers from the declaration of the procedure, and so do the structs that
// are fields of it. Each field is at the next multiple of its own size, and the struct is as large
// as a multiple of the largest of them, so that `DivT`, two `C_Int`, is 8 bytes and is passed in a
// register as one integer, and `Complex`, two `C_Double`, is 16 bytes and is passed as the address
// of a copy, as the calling convention of Windows on x64 says. A result of 8 bytes is in `rax`, and
// a bigger one is written to a place that the caller gives. A struct that a foreign procedure only
// points to keeps the layout of Mialu. The exit code is the number of wrong results, 0.

package c_structs

import foreign libc
import foreign ucrt "system:ucrtbase.lib"
import foreign user32 "system:User32.lib"

/// `div_t` of C, which `div` gives.
DivT :: struct ->
    quot: C_Int
    rem: C_Int

/// `lldiv_t` of C: two `long long`, 16 bytes, which `lldiv` of the universal C runtime writes to the place of the caller.
LongDivT :: struct ->
    quot: Int
    rem: Int

/// `_complex` of C.
Complex :: struct ->
    x: F64
    y: F64

/// A struct in a struct, which `_cabs` takes by value as the `_complex` that is in it: the structs
/// that are fields are laid out as C does too.
Measurement :: struct ->
    value: Complex

/// `POINT` of Windows, passed by value to `PtInRect`.
Point :: struct ->
    x: C_Int
    y: C_Int

foreign libc ->
    printf :: proc(format: C_Str, number: Int, expected: Int) Int -> ...
    puts :: proc(content: C_Str) Int -> ...
    div :: proc(numerator: C_Int, denominator: C_Int) DivT -> ...
    _cabs :: proc(measurement: Measurement) F64 -> ...

foreign ucrt ->
    lldiv :: proc(numerator: Int, denominator: Int) LongDivT -> ...

foreign user32 #(default_calling_convention("system")) ->
    PtInRect :: proc(rectangle: ^C_Int, point: Point) C_Int -> ...

check :: proc(wrong: ^Int, number: Int, expected: Int) ->
    if number not= expected ->
        printf("result %lld is not %lld\n", number, expected)
        wrong^ += 1

main :: proc() Int ->
    wrong := 0

    // 8 bytes, in `rax`.
    quotient := div(17, 5)
    check(@wrong, cast(Int)quotient.quot, 3)
    check(@wrong, cast(Int)quotient.rem, 2)
    negative := div(-17, 5)
    check(@wrong, cast(Int)negative.quot, -3)
    check(@wrong, cast(Int)negative.rem, -2)

    // 16 bytes, through the place that the caller gives.
    big := lldiv(1000000000000, 7)
    check(@wrong, big.quot, 142857142857)
    check(@wrong, big.rem, 1)

    // 16 bytes as an argument, which is the address of a copy.
    hypotenuse := _cabs(Measurement { value = Complex { x = 3.0, y = 4.0 } })
    check(@wrong, cast(Int)hypotenuse, 5)
    measurement := Measurement { value = Complex { x = 6.0, y = 8.0 } }
    check(@wrong, cast(Int)_cabs(measurement), 10)
    check(@wrong, cast(Int)measurement.value.x, 6)
    check(@wrong, cast(Int)measurement.value.y, 8)

    // 8 bytes as an argument, in a register: the rectangle is left, top, right and bottom.
    rectangle := [4]C_Int { 0, 0, 100, 50 }
    inside := Point { x = 10, y = 20 }
    outside := Point { x = 101, y = 20 }
    check(@wrong, cast(Int)PtInRect(@rectangle[0], inside), 1)
    check(@wrong, cast(Int)PtInRect(@rectangle[0], outside), 0)

    // The elements of an array are 8 bytes each, and the fields are at the places of C.
    points := [2]Point { Point { x = 1, y = 2 }, Point { x = 30, y = 40 } }
    check(@wrong, cast(Int)points[0].x, 1)
    check(@wrong, cast(Int)points[0].y, 2)
    check(@wrong, cast(Int)points[1].x, 30)
    check(@wrong, cast(Int)points[1].y, 40)
    check(@wrong, cast(Int)PtInRect(@rectangle[0], points[1]), 1)
    points[1].y = 99
    check(@wrong, cast(Int)PtInRect(@rectangle[0], points[1]), 0)

    if wrong == 0 ->
        puts("C structs: every result is right")
    return wrong
