// Procedures that return dynamic arrays, `[dynamic]T`, which their callers destroy.

package dynamic_array_return

import foreign libc

foreign libc ->
    printf :: proc(format: C_Str, value: Int) Int -> ...
    puts :: proc(content: C_Str) Int -> ...

Names :: struct ->
    items: [dynamic]Str

// A variable that `make` made is returned, and the caller destroys it.
squares :: proc(count: Int) [dynamic]Int ->
    result := make([dynamic]Int, 0)
    for i in 0..<count ->
        append(@result, i * i)
    return result

zeros :: proc(count: Int) [dynamic]Int ->
    return make([dynamic]Int, count)

none :: proc() [dynamic]Int ->
    return [dynamic]Int

// The elements are in the arena, also the ones that the caller appends.
in_arena :: proc(arena: ^Arena_Allocator) [dynamic]Int ->
    result := make([dynamic]Int, 0, arena)
    append(@result, 1, 2)
    return result

forwarded :: proc() [dynamic]Int ->
    return squares(4)

names_of :: proc(names: Names) [dynamic]Str ->
    return names.items

// One of several returned values.
counted :: proc(count: Int) ([dynamic]Int, Int) ->
    numbers := squares(count)
    return numbers, count

// A type parameter is the type of the elements.
repeated :: proc(value: $T, count: Int) [dynamic]T ->
    result := make([dynamic]T, 0)
    for i in 0..<count ->
        append(@result, value)
    return result

sum :: proc(numbers: []Int) Int ->
    total := 0
    for number in numbers ->
        total += number
    return total

// 285 + 1000
sum_of_squares :: proc() Int ->
    numbers := squares(10)
    defer destroy(numbers)
    append(@numbers, 1000)
    return sum(numbers[:])

// 4 zeros, then the number that is appended to an empty one: 4 + 7
made_and_empty :: proc() Int ->
    first := zeros(4)
    defer destroy(first)
    second := none()
    defer destroy(second)
    append(@second, 7)
    return length_of(first) + sum(first[:]) + sum(second[:])

// 1 + 2 + 3 + 4 + 5 + 6
returned_from_an_arena :: proc() Int ->
    memory := make([]Byte, 4096)
    defer destroy(memory)
    arena := Arena_Allocator { memory = memory, used = 0 }
    numbers := in_arena(@arena)
    append(@numbers, 3, 4, 5, 6)
    return sum(numbers[:])

// 0 + 1 + 4 + 9, the field of a struct literal given a call
through_a_field :: proc() Int ->
    names := Names { items = make([dynamic]Str, 0) }
    append(@names.items, "a", "b")
    items := names_of(names)
    defer destroy(items)
    numbers := forwarded()
    defer destroy(numbers)
    return sum(numbers[:]) * 10 + length_of(items)

// 30 * 100 + 5, and 3 elements of 'ab'
several_and_generic :: proc() Int ->
    numbers, count := counted(5)
    defer destroy(numbers)
    texts := repeated("ab", 3)
    defer destroy(texts)
    pointer : ^proc(Int) [dynamic]Int = squares
    more := pointer(3)
    defer destroy(more)
    return (sum(numbers[:]) * 100 + count) * 100 + length_of(texts) * 10 + sum(more[:])

main :: proc() Int ->
    // Many arrays, each destroyed, so that the memory is given back.
    for i in 0..<10000 ->
        numbers := squares(100)
        destroy(numbers)
    if sum_of_squares() not= 1285 ->
        printf("sum_of_squares gave %lld\n", sum_of_squares())
        return 1
    if made_and_empty() not= 11 ->
        printf("made_and_empty gave %lld\n", made_and_empty())
        return 2
    if returned_from_an_arena() not= 21 ->
        printf("returned_from_an_arena gave %lld\n", returned_from_an_arena())
        return 3
    if through_a_field() not= 142 ->
        printf("through_a_field gave %lld\n", through_a_field())
        return 4
    if several_and_generic() not= 300535 ->
        printf("several_and_generic gave %lld\n", several_and_generic())
        return 5
    puts("dynamic array return: every result is right")
    return 0
