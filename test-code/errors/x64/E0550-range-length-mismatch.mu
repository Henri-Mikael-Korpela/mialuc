package E0550_range_length_mismatch

SIZE :: 2

main :: proc() Int ->
    a := [const]Int { 1, 2, 3 }
    a[:SIZE] = a[0:]
    return 0
