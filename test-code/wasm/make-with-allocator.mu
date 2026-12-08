// `make` with an allocator: the elements are given out by its arena, or by the heap.

package make_allocator

from_arena :: proc() Int ->
    memory := make([]Byte, 64)
    for index in 0..<64 ->
        memory[index] = 255
    arena := Arena_Allocator { memory = memory, used = 3 }
    allocator := @arena
    first := make([]Int, 2, allocator)
    words := make([]Str, 2, allocator)
    words[1] = "two"
    result := arena.used
    if not (first[0] == 0 and first[1] == 0 and words[0] == "" and words[1] == "two") ->
        result = -1
    if not (memory[7] == 255 and memory[8] == 0 and memory[56] == 255) ->
        result = -2
    destroy(memory)
    return result

from_general_purpose :: proc() Int ->
    general := transmute(^General_Purpose_Allocator)context.allocator
    before := general.allocation_count
    numbers := make([]Int, 3, context.allocator)
    result := general.allocation_count - before
    result = result * 10 + length_of(numbers) + numbers[2]
    destroy(numbers)
    return result

too_large :: proc() Int ->
    memory := make([]Byte, 8)
    arena := Arena_Allocator { memory = memory, used = 0 }
    allocator := @arena
    numbers := make([]Int, 2, allocator)
    return length_of(numbers)

/// An allocator of the program's own: it starts with an `Allocator`, so that a pointer to it is a
/// `^Allocator`, and its procedures get it back with `transmute`.
Counting_Allocator :: struct ->
    allocator: Allocator
    given: Int
    returned: Int

counting_allocate :: proc(allocator: ^Allocator, size: Int) ([]Byte, Bool) ->
    counting := transmute(^Counting_Allocator)allocator
    counting.given += 1
    return make([]Byte, size), true

counting_deallocate :: proc(allocator: ^Allocator, piece: []Byte) ->
    counting := transmute(^Counting_Allocator)allocator
    counting.returned += 1
    destroy(piece)

/// `make` and a dynamic array use the allocator of the program's own, and `destroy` gives back to it.
own_allocator :: proc() Int ->
    counting := Counting_Allocator { allocator = Allocator { allocate = counting_allocate, deallocate = counting_deallocate }, given = 0, returned = 0 }
    numbers := make([]Int, 3, @counting)
    list := make([dynamic]Int, 0, @counting)
    for i in 0..<20 ->
        append(@list, i)
    total := length_of(numbers) + length_of(list) + list[19]
    destroy(list)
    // The pieces of the list were given back, and `numbers` was not.
    if not (counting.returned == counting.given - 1) ->
        return -1
    return total
