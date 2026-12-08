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

main :: proc() Int ->
    wrong := 0
    general := transmute(^General_Purpose_Allocator)context.allocator
    before := general.allocation_count
    numbers := make([]Int, 3, context.allocator)
    wrong += check("a general purpose allocator gives elements", length_of(numbers) == 3 and numbers[2] == 0)
    wrong += check("and counts them", general.allocation_count == before + 1)
    destroy(numbers)

    memory := make([]Byte, 64)
    for index in 0..<64 ->
        memory[index] = 255
    arena := Arena_Allocator { memory = memory, used = 3 }
    allocator := @arena
    first := make([]Int, 2, allocator)
    wrong += check("an arena gives elements that are zero", length_of(first) == 2 and first[0] == 0 and first[1] == 0)
    wrong += check("at a multiple of 8", arena.used == 24 and memory[7] == 255 and memory[8] == 0 and memory[24] == 255)
    words := make([]Str, 2, allocator)
    words[1] = "two"
    wrong += check("strings too", arena.used == 56 and words[0] == "" and words[1] == "two")
    rest := make([]Byte, 8, allocator)
    wrong += check("all of it", arena.used == 64 and length_of(rest) == 8)
    none := make([]Byte, 0, allocator)
    wrong += check("and then nothing", length_of(none) == 0 and arena.used == 64)
    destroy(memory)
    wrong += check("an allocator of its own gives the elements", own_allocator() == 42)
    return wrong
