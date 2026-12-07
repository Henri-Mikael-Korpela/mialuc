// A dynamic array can be a field of a struct. Its elements are on the heap, so that they are there
// after the procedure that appended them returns, unlike those of a variable, and `destroy` of a
// slice of them gives them back.

package dynamic_array_fields

import "mu:strings"

List :: struct ->
    items: [dynamic]Int
    tag: Int

/// Appends through a pointer, so the elements must outlive this procedure.
push :: proc(list: ^List, value: Int) ->
    append(@list.items, value, value * 10)

/// Appends a value and gives another, which `append` of the same field takes after it.
push_and_give :: proc(list: ^List, value: Int) Int ->
    append(@list.items, value)
    return value + 1

sum_of_pushed :: proc(count: Int) Int ->
    list := List {}
    for i in 0..<count ->
        push(@list, i)
    total := 0
    for value in list.items ->
        total += value
    destroy(list.items[:])
    return total

appended_while_appending :: proc() Int ->
    list := List { items = [dynamic]Int, tag = 7 }
    append(@list.items, push_and_give(@list, 1))
    result := list.items[0] * 100 + list.items[1] * 10 + list.tag
    destroy(list.items[:])
    return result

/// The number of bytes of a built text, or -1 when it is not the text that was appended.
built_text_length :: proc() Int ->
    builder := mu.str_builder_make(context.allocator)
    mu.str_builder_append_str(@builder, "héllo ")
    mu.str_builder_append_rune(@builder, '€')
    count := length_of(builder.data)
    if not (mu.str_builder_to_str(@builder) == "héllo €") ->
        count = -1
    destroy(builder.data[:])
    return count
