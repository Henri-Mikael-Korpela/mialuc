// A `Byte` is made an `F32` or an `F64` with one cast, `cast(F64)b`, without a cast to an `Int`
// first: the number of the byte, from 0 to 255, comes out exactly. It is the same for a `Byte` that
// is a variable, an element of an array or an array slice, a field of a struct and what a pointer
// points to. The exit code of the program is the number of results that are not what they should be.

package byte_to_float

import foreign libc

foreign libc ->
    printf :: proc(format: C_Str, value: F64) Int -> ...
    puts :: proc(content: C_Str) Int -> ...

Pixel :: struct ->
    red: Byte
    green: Byte

check :: proc(format: C_Str, value: F64, expected: F64) Int ->
    printf(format, value)
    if value == expected ->
        puts("")
        return 0
    puts(" (wrong)")
    return 1

of_variable :: proc() F64 ->
    b : Byte = 255
    return cast(F64)b

/// The cast binds tighter than the operators, so each byte is made a float before the product.
in_arithmetic :: proc() F64 ->
    a : Byte = 200
    b : Byte = 3
    return cast(F64)a * cast(F64)b / 4.0

narrow :: proc() F64 ->
    b : Byte = 129
    f := cast(F32)b
    return cast(F64)f

of_element :: proc(bytes: []Byte, index: Int) F64 ->
    return cast(F64)bytes[index] * 0.5

of_field :: proc(pixel: Pixel) F64 ->
    return cast(F64)pixel.red + cast(F64)pixel.green * 256.0

of_pointer :: proc(b: ^Byte) F64 ->
    return cast(F64)b^

main :: proc() Int ->
    failures := 0
    failures += check("a Byte of 255 as an F64, 255: %f", of_variable(), 255.0)
    failures += check("200 * 3 / 4 with casts, 150: %f", in_arithmetic(), 150.0)
    failures += check("a Byte as an F32, then an F64, 129: %f", narrow(), 129.0)
    values := [3]Byte { 10, 20, 30 }
    failures += check("an element, 20 * 0.5 = 10: %f", of_element(values[:], 1), 10.0)
    failures += check("a field, 7 + 2 * 256 = 519: %f", of_field(Pixel { red = 7, green = 2 }), 519.0)
    last : Byte = 33
    failures += check("what a pointer points to, 33: %f", of_pointer(@last), 33.0)
    return failures
