package E0511_comparison_bytes_string_not_ascii

main :: proc() Int ->
    bytes := [const]Byte { 195, 169 }
    same := bytes[:] == "é"
    return 0
