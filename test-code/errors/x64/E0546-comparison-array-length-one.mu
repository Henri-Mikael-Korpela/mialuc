package E0546_comparison_array_length_one

main :: proc() Int ->
    x := [const]Int { 1 }
    y := [const]Int { 1, 2, 3 }
    same := x == y
    return 0
