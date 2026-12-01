package E0507_dynamic_array_argument

// A compile-time array is passed by its name, but a dynamic array is passed as a slice, `numbers[:]`.
sum :: proc(elements: []Int) Int ->
    return length_of(elements)

main :: proc() Int ->
    numbers := [dynamic]Int
    return sum(numbers)
