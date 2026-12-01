package E0511_comparison_sequence_element_types

main :: proc() Int ->
    x := [const]Int { 1, 2 }
    y := [const]Bool { true, false }
    same := x == y
    return 0
