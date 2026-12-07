// The types of C: `C_Int`, `C_UInt`, `C_Float` and `C_Double` have the sizes that they have in C
// in the memory of the module, 4 bytes for each but a `C_Double`, which has 8. JavaScript reads and
// writes an array of them as an `Int32Array`, a `Uint32Array`, a `Float32Array` or a `Float64Array`.

package c_types

import foreign js "functions"

foreign js ->
    squares :: proc(target: ^C_Int, count: Int) -> ...
    halves :: proc(target: ^C_Float, count: Int) -> ...

c_int :: proc(number: Int) C_Int ->
    return cast(C_Int)int_to_i32(number)

/// JavaScript writes the numbers 0, 1, 4 and 9 into the array, and the program adds them.
sum_of_squares :: proc() Int ->
    values := [4]C_Int { .. = c_int(0) }
    squares(@values[0], length_of(values))
    total : C_Int
    for value in values ->
        total += value
    return cast(Int)total

/// Writing one element from JavaScript leaves the ones next to it.
neighbours :: proc() Int ->
    values := [3]C_Int { c_int(10), c_int(20), c_int(30) }
    squares(@values[1], 1)
    return cast(Int)(values[0] + values[1] + values[2])

sum_of_halves :: proc() Bool ->
    values := [dynamic]C_Float
    for i in 0..<4 ->
        append(@values, cast(C_Float)0.0)
    halves(@values[0], length_of(values))
    total : C_Float
    for value in values ->
        total += value
    return total == cast(C_Float)3.0

wrapped :: proc() Int ->
    largest := cast(C_Int)int_to_i32(2147483647)
    return cast(Int)(largest + c_int(1))

doubled :: proc(value: C_Double) C_Double ->
    return value + value
