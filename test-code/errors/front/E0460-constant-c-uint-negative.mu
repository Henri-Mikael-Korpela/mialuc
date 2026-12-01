package E0460_constant_c_uint_negative

LIMIT : C_UInt : 4

// The untyped number is the type of the other operand, which cannot be below zero.
BELOW :: LIMIT - -1

main :: proc() Int ->
    return 0
