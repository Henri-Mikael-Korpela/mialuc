package E0543_variable_byte_typed_rune

// A constant that has the type `Rune` is not untyped, so it is not a `Byte` here.
LETTER : Rune : 'a'

main :: proc() Int ->
    value : Byte = LETTER
    return 0
