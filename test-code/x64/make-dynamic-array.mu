// `make` constructs a dynamic array: `make([dynamic]T, count)` has `count` elements that are zero,
// and can be appended to. With an allocator, the elements are of it, also after `append` has made
// room for more. The exit code of the program is the number of wrong results, 0.

package make_dynamic_array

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

sum :: proc(values: []Int) Int ->
    total := 0
    for value in values ->
        total += value
    return total

/// The elements are not in the temporary storage, so they are there after the procedure returns.
list_make :: proc(allocator: ^Allocator) List ->
    return List { items = make([dynamic]Int, 3, allocator), tag = 7 }

main :: proc() Int ->
    wrong := 0

    numbers := make([dynamic]Int, 3)
    defer destroy(numbers)
    wrong += check("elements of a new array: %lld", length_of(numbers), 3)
    wrong += check("which are zero: %lld", sum(numbers[:]), 0)
    numbers[0] = 5
    for i in 0..<20 ->
        append(@numbers, i)
    wrong += check("after appending: %lld", length_of(numbers), 23)
    wrong += check("and their sum: %lld", sum(numbers[:]), 195)

    list := list_make(context.allocator)
    append(@list.items, 4, 5)
    wrong += check("a field has its elements: %lld", length_of(list.items), 5)
    wrong += check("and their sum: %lld", sum(list.items[:]), 9)
    wrong += check("and the other field: %lld", list.tag, 7)
    destroy(list.items)
    wrong += check("and none once destroyed: %lld", length_of(list.items), 0)

    memory := make([]Byte, 4096)
    defer destroy(memory)
    arena := Arena_Allocator { memory = memory, used = 0 }
    allocator := Allocator { arena = @arena, general_purpose = nil }
    kept := list_make(@allocator)
    used_before := arena.used
    wrong += check("bytes of the arena in use: %lld", used_before, 24)
    for i in 0..<20 ->
        append(@kept.items, i)
    wrong += check("a grown array of an arena: %lld", sum(kept.items[:]), 190)
    if arena.used == used_before ->
        puts("the arena did not give the room (wrong)")
        wrong += 1
    // The elements of an arena are not given back one array at a time.
    destroy(kept.items)

    bytes := make([dynamic]Byte, 0, @allocator)
    defer destroy(bytes)
    append(@bytes, 'o', 'k')
    wrong += check("bytes of an arena: %lld", length_of(bytes), 2)

    builder := mu.str_builder_make(@allocator)
    defer mu.str_builder_destroy(@builder)
    mu.str_builder_append_str(@builder, "héllo")
    wrong += check("bytes of a built text: %lld", length_of(builder.data), 6)

    return wrong
