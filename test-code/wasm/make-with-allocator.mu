// `make` with an allocator: the elements are given out by its arena, or by the heap.

package make_allocator

from_arena :: proc() Int ->
    memory := make([]Byte, 64)
    for index in 0..<64 ->
        memory[index] = 255
    arena := Arena_Allocator { memory = memory, used = 3 }
    allocator := Allocator { arena = @arena, general_purpose = nil }
    first := make([]Int, 2, @allocator)
    words := make([]Str, 2, @allocator)
    words[1] = "two"
    result := arena.used
    if not (first[0] == 0 and first[1] == 0 and words[0] == "" and words[1] == "two") ->
        result = -1
    if not (memory[7] == 255 and memory[8] == 0 and memory[56] == 255) ->
        result = -2
    destroy(memory)
    return result

from_general_purpose :: proc() Int ->
    before := context.allocator.general_purpose.allocation_count
    numbers := make([]Int, 3, context.allocator)
    result := context.allocator.general_purpose.allocation_count - before
    result = result * 10 + length_of(numbers) + numbers[2]
    destroy(numbers)
    return result

too_large :: proc() Int ->
    memory := make([]Byte, 8)
    arena := Arena_Allocator { memory = memory, used = 0 }
    allocator := Allocator { arena = @arena, general_purpose = nil }
    numbers := make([]Int, 2, @allocator)
    return length_of(numbers)
