package E0548_comparison_string_length_mismatch

main :: proc() Int ->
    word := [const]Byte { 105, 102, 33 }
    same := word == "if"
    return 0
