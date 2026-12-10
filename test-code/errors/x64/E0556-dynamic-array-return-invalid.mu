package E0556_dynamic_array_return_invalid

numbers :: proc() [dynamic]Int ->
    result := [dynamic]Int
    append(@result, 1)
    return result

main :: proc() Int ->
    result := numbers()
    return 0
