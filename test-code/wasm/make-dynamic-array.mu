// `make` constructs a dynamic array: `make([dynamic]T, count)` has `count` elements that are zero,
// and can be appended to. With an allocator, the elements are of it, also after `append` has made
// room for more.

package make_dynamic_array

import "mu:strings"

List :: struct ->
    items: [dynamic]Int
    tag: Int

sum :: proc(values: []Int) Int ->
    total := 0
    for value in values ->
        total += value
    return total

/// The elements are not in the temporary storage, so they are there after the procedure returns.
list_make :: proc(allocator: ^Allocator) List ->
    return List { items = make([dynamic]Int, 3, allocator), tag = 7 }

appended_to_a_variable :: proc() Int ->
    numbers := make([dynamic]Int, 3)
    defer destroy(numbers)
    numbers[0] = 5
    for i in 0..<20 ->
        append(@numbers, i)
    return length_of(numbers) * 1000 + sum(numbers[:])

appended_to_a_field :: proc() Int ->
    list := list_make(context.allocator)
    append(@list.items, 4, 5)
    result := length_of(list.items) * 1000 + sum(list.items[:]) * 10 + list.tag
    destroy(list.items)
    return result + length_of(list.items)

/// The sum of an array that grew in an arena, or -1 when the arena did not give the room.
grown_in_an_arena :: proc() Int ->
    memory := make([]Byte, 4096)
    defer destroy(memory)
    arena := Arena_Allocator { memory = memory, used = 0 }
    allocator := Allocator { arena = @arena, general_purpose = nil }
    kept := list_make(@allocator)
    used_before := arena.used
    for i in 0..<20 ->
        append(@kept.items, i)
    result := sum(kept.items[:])
    if arena.used == used_before ->
        result = -1
    // The elements of an arena are not given back one array at a time.
    destroy(kept.items)
    return result

built_text_length :: proc() Int ->
    builder := mu.str_builder_make(context.allocator)
    defer mu.str_builder_destroy(@builder)
    mu.str_builder_append_str(@builder, "héllo")
    return length_of(builder.data)
