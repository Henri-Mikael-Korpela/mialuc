package E0460_constant_byte_rune_not_ascii

// A rune above 127 takes more than one byte in UTF-8, so it is not a `Byte`.
ACCENT : Byte : 'é'

main :: proc() Int ->
    return 0
