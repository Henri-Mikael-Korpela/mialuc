package E0545_comparison_array_slice_mismatch

main :: proc() Int ->
    a := [const]Int { 2, 3, 5 }
    b := [const]Int { 2, 3, 5 }
    are_same := a == b[:]
    return 0
