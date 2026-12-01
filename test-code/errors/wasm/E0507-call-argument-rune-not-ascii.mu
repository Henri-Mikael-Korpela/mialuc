package E0507_call_argument_rune_not_ascii

is_byte :: proc(b: Byte, wanted: Byte) Bool ->
    return b == wanted

main :: proc() Int ->
    found := is_byte(65, 'é')
    return 0
