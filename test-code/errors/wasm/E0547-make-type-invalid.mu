package E0547_make_type_invalid

main :: proc() Int ->
    bytes := make([4]Byte, 4)
    return 0
