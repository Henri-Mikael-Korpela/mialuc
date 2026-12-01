package E0511_comparison_sequence_elements_invalid

main :: proc() Int ->
    a := [const]F64 { 1.5, 2.5 }
    b := [const]F64 { 1.5, 2.5 }
    same := a == b
    return 0
