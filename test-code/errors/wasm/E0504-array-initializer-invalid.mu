package E0504_array_initializer_invalid

main :: proc() Int ->
    a := [2]Int { 1, 2 }
    b : [2]Int = a
    return 0
