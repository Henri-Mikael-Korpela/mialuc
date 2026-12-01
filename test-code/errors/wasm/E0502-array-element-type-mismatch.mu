package E0502_array_element_type_mismatch

main :: proc() Int ->
    a := [3]Int { 1, "b", 3 }
    return 0
