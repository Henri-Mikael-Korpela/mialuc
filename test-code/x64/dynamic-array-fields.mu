// A dynamic array can be a field of a struct. Its elements are on the heap, so that they are there
// after the procedure that appended them returns, unlike those of a variable, and `destroy` of a
// slice of them gives them back. The exit code of the program is the number of wrong results, 0.

package dynamic_array_fields

import "mu:strings"

import foreign libc

foreign libc ->
    printf :: proc(format: C_Str, number: Int) Int -> ...
    puts :: proc(content: C_Str) Int -> ...

List :: struct ->
    items: [dynamic]Int
    tag: Int

/// Prints a line with the number, and counts it as wrong when it is not what was expected.
check :: proc(format: C_Str, number: Int, expected: Int) Int ->
    printf(format, number)
    if number == expected ->
        puts("")
        return 0
    puts(" (wrong)")
    return 1

/// Appends through a pointer, so the elements must outlive this procedure.
push :: proc(list: ^List, value: Int) ->
    append(@list.items, value, value * 10)

/// Appends a value and gives another, which `append` of the same field takes after it.
push_and_give :: proc(list: ^List, value: Int) Int ->
    append(@list.items, value)
    return value + 1

sum :: proc(values: []Int) Int ->
    total := 0
    for value in values ->
        total += value
    return total

number_of :: proc(is_true: Bool) Int ->
    if is_true ->
        return 1
    return 0

main :: proc() Int ->
    wrong := 0

    list := List {}
    for i in 0..<100 ->
        push(@list, i)
    wrong += check("the list has %lld elements", length_of(list.items), 200)
    wrong += check("the last one is %lld", list.items[199], 990)
    wrong += check("their sum is %lld", sum(list.items[:]), 54450)
    destroy(list.items[:])

    other := List { items = [dynamic]Int, tag = 7 }
    append(@other.items, push_and_give(@other, 1))
    wrong += check("a value that appends gives %lld elements", length_of(other.items), 2)
    wrong += check("in the order of the appends, %lld", other.items[0] * 10 + other.items[1], 12)
    wrong += check("and the next field is %lld", other.tag, 7)
    destroy(other.items[:])

    builder := mu.str_builder_make(context.allocator)
    mu.str_builder_append_str(@builder, "héllo ")
    mu.str_builder_append_rune(@builder, '€')
    wrong += check("the builder has %lld bytes", length_of(builder.data), 10)
    wrong += check("and they are the text: %lld", number_of(mu.str_builder_to_str(@builder) == "héllo €"), 1)
    destroy(builder.data[:])
    return wrong
