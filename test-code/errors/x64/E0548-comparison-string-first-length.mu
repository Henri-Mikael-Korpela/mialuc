package E0548_comparison_string_first_length

WORD :: "f"

main :: proc() Int ->
    word := [const]Byte { 105, 102 }
    same := WORD not= word
    return 0
