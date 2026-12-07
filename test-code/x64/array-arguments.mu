// A compile-time array is passed to a procedure by its name, where the parameter is an array slice:
// it stands for the slice of all of its elements, so `[:]` is only written to say which part is
// meant. The exit code of the program is the number of wrong results, 0.

package array_arguments

import "mu:encoding"
import "mu:slices"

import foreign libc

foreign libc ->
    printf :: proc(format: C_Str, number: Int) Int -> ...
    puts :: proc(content: C_Str) Int -> ...

/// A part of the program that changes the elements that it is given.
fill :: proc(buffer: []Byte, value: Byte) ->
    for index in 0..<length_of(buffer) ->
        buffer[index] = value

sum :: proc(elements: []Int) Int ->
    total := 0
    for element in elements ->
        total += element
    return total

/// A polymorphic procedure gets the type of the elements from the array.
count_of :: proc(elements: []$T, wanted: T) Int ->
    count := 0
    for element in elements ->
        if element == wanted ->
            count += 1
    return count

/// Passes an array that it was given on to another procedure.
sum_twice :: proc(elements: []Int) Int ->
    return sum(elements) * 2

/// The whole of an array is its name alone, and a part of it is a slice with its bounds.
sums :: proc() Int ->
    numbers := [const]Int { 1, 2, 3, 4, 5 }
    return sum(numbers) * 10000 + sum(numbers[1:4]) * 100 + sum([const]Int { 20, 22 })

/// The procedure writes in the array itself, because nothing is copied.
filled :: proc() Int ->
    bytes := [8]Byte { .. = '.' }
    fill(bytes, '-')
    fill(bytes[:3], '#')
    return count_of(bytes, '#') * 100 + count_of(bytes, '-') * 10 + count_of(bytes, '.')

/// A length that a constant gives, and a call through a pointer to a procedure.
SIZE :: 6

through_a_pointer :: proc() Int ->
    values := [SIZE]Int { .. = 7 }
    add_up := sum
    return add_up(values) * 1000 + sum_twice(values)

/// The standard library and the built-in procedures take whole arrays the same way.
found :: proc() Int ->
    letters := [const]Byte { 'm', 'i', 'a', 'l', 'u' }
    text, is_text := mu.utf8_decode(letters)
    if not is_text ->
        return -1
    return mu.find_first_index_of(letters, 'l') * 10 + length_of(text)

/// A dynamic array is not a compile-time array, so a slice of its elements is passed.
grown :: proc() Int ->
    numbers := [dynamic]Int
    append(@numbers, 10, 20, 30)
    return sum(numbers[:])

/// Prints a line with the number, and counts it as wrong when it is not what was expected.
check :: proc(format: C_Str, number: Int, expected: Int) Int ->
    printf(format, number)
    if number == expected ->
        puts("")
        return 0
    puts(" (wrong)")
    return 1

main :: proc() Int ->
    wrong := 0
    wrong += check("the sums are %lld", sums(), 150942)
    wrong += check("the filled bytes are %lld", filled(), 350)
    wrong += check("through a pointer %lld", through_a_pointer(), 42084)
    wrong += check("found %lld", found(), 35)
    wrong += check("grown %lld", grown(), 60)
    return wrong
