// The built-in procedure `last_index_of`, which gives the index of the last element of a
// compile-time array, an array slice or a dynamic array, as `length_of(a) - 1` does.
// The exit code of the program is the number of wrong results, 0.

package last_index

import foreign libc

foreign libc ->
    printf :: proc(format: C_Str, number: Int) Int -> ...
    puts :: proc(content: C_Str) Int -> ...

/// The last index of a compile-time array.
of_array :: proc() Int ->
    numbers := [const]Int { 3, 6, 9 }
    return last_index_of(numbers)

/// Of an array slice, which is the last index of what it views and not of the whole array, and of a
/// slice that a range makes where it is given.
of_slice :: proc() Int ->
    numbers := [const]Int { 1, 2, 3, 4, 5 }
    start := numbers[:3]
    return last_index_of(start) * 100 + last_index_of(numbers[1:4]) * 10 + last_index_of(numbers[4:])

/// Of a dynamic array, whose last index grows with it.
of_dynamic_array :: proc() Int ->
    grown := [dynamic]Int
    append(@grown, 4)
    first := last_index_of(grown)
    append(@grown, 5, 6)
    return first * 10 + last_index_of(grown)

/// Of the elements that `make` makes.
of_made_elements :: proc() Int ->
    bytes := make([]Byte, 42)
    defer destroy(bytes)
    return last_index_of(bytes)

/// The index is that of the last element, whatever the size of the elements.
element_at_last_index :: proc() Int ->
    bytes := [const]Byte { 1, 2, 3 }
    words := [const]Str { "a", "bb" }
    return cast(Int)bytes[last_index_of(bytes)] * 10 + length_of(words[last_index_of(words)])

/// A sequence with no elements has the index -1.
of_nothing :: proc(count: Int) Int ->
    numbers := [const]Int { 1, 2, 3 }
    return last_index_of(numbers[:count])

give :: proc(numbers: []Int, calls: ^Int) []Int ->
    calls^ = calls^ + 1
    return numbers

/// The sequence is worked out once.
argument_evaluated_once :: proc() Int ->
    numbers := [const]Int { 1, 2, 3, 4 }
    calls := 0
    index := last_index_of(give(numbers, @calls))
    return index * 10 + calls

double :: proc(number: Int) Int ->
    return number * 2

/// It is a value like any other, here an argument, an operand and the end of a range.
in_expressions :: proc() Int ->
    numbers := [const]Int { 5, 6, 7, 8 }
    sum := 0
    for index in 0..<last_index_of(numbers) ->
        sum += numbers[index]
    return double(last_index_of(numbers)) * 100 + sum

check :: proc(format: C_Str, number: Int, expected: Int) Int ->
    printf(format, number)
    if number == expected ->
        puts("")
        return 0
    puts(" (wrong)")
    return 1

main :: proc() Int ->
    wrong := 0
    wrong += check("of_array: %lld", of_array(), 2)
    wrong += check("of_slice: %lld", of_slice(), 220)
    wrong += check("of_dynamic_array: %lld", of_dynamic_array(), 2)
    wrong += check("of_made_elements: %lld", of_made_elements(), 41)
    wrong += check("element_at_last_index: %lld", element_at_last_index(), 32)
    wrong += check("of_nothing 2: %lld", of_nothing(2), 1)
    wrong += check("of_nothing 0: %lld", of_nothing(0), -1)
    wrong += check("argument_evaluated_once: %lld", argument_evaluated_once(), 31)
    wrong += check("in_expressions: %lld", in_expressions(), 618)
    return wrong
