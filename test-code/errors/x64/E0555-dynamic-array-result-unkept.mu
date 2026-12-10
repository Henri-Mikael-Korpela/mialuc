package E0555_dynamic_array_result_unkept

numbers :: proc() [dynamic]Int ->
    return make([dynamic]Int, 3)

main :: proc() Int ->
    return length_of(numbers())
