package E0501_arithmetic_c_type

/// A type of C is a type of its own, also next to the type that it works like.
sum :: proc(first: C_Int, second: I32) C_Int ->
    return first + second

main :: proc() Int ->
    return 0
