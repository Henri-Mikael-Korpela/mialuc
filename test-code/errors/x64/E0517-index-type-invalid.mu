package E0517_index_type_invalid

main :: proc() Int ->
    a := [3]Int { 1, 2, 3 }
    x := a["i"]
    return 0
