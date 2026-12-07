// `make` with an allocator: the elements are given out by its arena, or by the heap. The exit code of
// the program is the number of checks that failed, so 0 means that all of them passed.

package make_allocator

import foreign libc
import "mu:allocator"

foreign libc ->
    puts :: proc(content: C_Str) Int -> ...

check :: proc(label: C_Str, holds: Bool) Int ->
    puts(label)
    if holds ->
        return 0
    puts("    FAILED")
    return 1

main :: proc() Int ->
    wrong := 0
    before := context.allocator.general_purpose.allocation_count
    numbers := make([]Int, 3, context.allocator)
    wrong += check("a general purpose allocator gives elements", length_of(numbers) == 3 and numbers[2] == 0)
    wrong += check("and counts them", context.allocator.general_purpose.allocation_count == before + 1)
    destroy(numbers)

    memory := make([]Byte, 64)
    for index in 0..<64 ->
        memory[index] = 255
    arena := Arena_Allocator { memory = memory, used = 3 }
    allocator := Allocator { arena = @arena, general_purpose = nil }
    first := make([]Int, 2, @allocator)
    wrong += check("an arena gives elements that are zero", length_of(first) == 2 and first[0] == 0 and first[1] == 0)
    wrong += check("at a multiple of 8", arena.used == 24 and memory[7] == 255 and memory[8] == 0 and memory[24] == 255)
    words := make([]Str, 2, @allocator)
    words[1] = "two"
    wrong += check("strings too", arena.used == 56 and words[0] == "" and words[1] == "two")
    rest := make([]Byte, 8, @allocator)
    wrong += check("all of it", arena.used == 64 and length_of(rest) == 8)
    none := make([]Byte, 0, @allocator)
    wrong += check("and then nothing", length_of(none) == 0 and arena.used == 64)
    destroy(memory)
    return wrong
