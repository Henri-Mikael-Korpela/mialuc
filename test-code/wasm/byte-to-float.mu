package byte_to_float

Pixel :: struct ->
    red: Byte
    green: Byte

/// A `Byte` is made an `F64` or an `F32` with one cast, without a cast to an `Int` first.
of_variable :: proc() F64 ->
    b : Byte = 255
    return cast(F64)b

of_variable_f32 :: proc() F32 ->
    b : Byte = 200
    return cast(F32)b

/// The cast binds tighter than the operators, so each byte is made a float before the product.
in_arithmetic :: proc() F64 ->
    a : Byte = 200
    b : Byte = 3
    return cast(F64)a * cast(F64)b / 4.0

/// An element of an array or of an array slice, a field of a struct and what a pointer points to.
of_element :: proc(bytes: []Byte, index: Int) F64 ->
    return cast(F64)bytes[index] * 0.5

of_field :: proc() F64 ->
    pixel := Pixel { red = 7, green = 2 }
    return cast(F64)pixel.red + cast(F64)pixel.green * 256.0

of_pointer :: proc(b: ^Byte) F64 ->
    return cast(F64)b^

through_pointer :: proc() F64 ->
    last : Byte = 33
    return of_pointer(@last)

through_slice :: proc() F64 ->
    values := [3]Byte { 10, 20, 30 }
    return of_element(values[:], 1)
