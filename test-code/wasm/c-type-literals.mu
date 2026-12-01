// Untyped numbers become the types of C: integer literals, and float literals with no fraction, are
// `C_Int` and `C_UInt` values where they are wanted, and integer and float literals are `C_Float`
// and `C_Double` values.

package c_type_literals

HALF :: 0.5

LOWEST : C_Int : -2147483648
HIGHEST : C_UInt : 4294967295.0
SCALE : C_Float : 4

sum_of_integers :: proc() Int ->
    values := [4]C_Int { 1, 2.0, -3, 40.0 }
    values[0] += 2.0
    total : C_Int = 0
    for value in values ->
        total += value
    return cast(Int)total

largest_unsigned :: proc() Int ->
    value : C_UInt = 4294967295
    if value not= HIGHEST ->
        return 0
    return cast(Int)(cast(U64)value)

lowest :: proc() C_Int ->
    return LOWEST

scaled :: proc() C_Float ->
    weight : C_Float = 3
    weight += HALF
    return weight * SCALE

rounded :: proc() C_Float ->
    return 16777217

exact :: proc() C_Double ->
    return 16777217

kind_of :: proc(code: Int) Int ->
    narrow : C_Int = 0
    for i in 0..<code ->
        narrow += 1.0
    match narrow ->
        case 0 ->
            return 10
        case 1.0 ->
            return 20
        case 2..<=5.0 ->
            return 30
        case ->
            return 40
