// A field of a struct that is an array with a written length, as in `cells: [4]Int`. Its elements
// are in the struct, laid out as C lays out an array in a struct, so a struct has the room of all of
// them, a copy of it has elements of its own, and a procedure that is given the struct or a pointer
// to it reaches them. The exit code of the program is the number of wrong results, 0.

package arrays_in_structs

import foreign libc

foreign libc ->
    printf :: proc(format: C_Str, number: Int) Int -> ...
    puts :: proc(content: C_Str) Int -> ...

Color :: struct ->
    r: Int
    g: Int

Matrix :: struct ->
    tag: Byte
    cells: [4]Int
    colors: [2]Color
    last: Int

check :: proc(format: C_Str, number: Int, expected: Int) Int ->
    printf(format, number)
    if number == expected ->
        puts("")
        return 0
    puts(" (wrong)")
    return 1

default_is_zero :: proc() Int ->
    m := Matrix {}
    return m.cells[0] + m.cells[3] + m.colors[1].g + m.last

element_assignment :: proc() Int ->
    m := Matrix {}
    m.cells[2] = 5
    m.cells[3] += 7
    m.colors[1].g = 100
    return m.cells[2] + m.cells[3] + m.colors[1].g

literal_fields :: proc() Int ->
    m := Matrix { tag = 1, cells = [4]Int { 1, 2, 3, 4 }, colors = [2]Color { Color { r = 1, g = 2 }, Color { r = 3, g = 4 } }, last = 9 }
    return m.cells[0] * 1000 + m.cells[3] * 100 + m.colors[1].r * 10 + m.last

copy_is_independent :: proc() Int ->
    a := Matrix {}
    a.cells[1] = 11
    b := a
    b.cells[1] = 22
    return a.cells[1] * 100 + b.cells[1]

sum_cells :: proc(m: Matrix) Int ->
    total := 0
    for value in m.cells ->
        total += value
    return total

pass_to_procedure :: proc() Int ->
    m := Matrix { tag = 0, cells = [4]Int { 1, 2, 3, 4 }, colors = [2]Color { Color {}, Color {} }, last = 0 }
    return sum_cells(m)

set_cell :: proc(m: ^Matrix, index: Int, value: Int) ->
    m.cells[index] = value

through_pointer :: proc() Int ->
    m := Matrix {}
    set_cell(@m, 3, 40)
    set_cell(@m, 0, 2)
    return m.cells[0] + m.cells[3]

length_and_slice :: proc() Int ->
    m := Matrix {}
    m.cells[1] = 6
    m.cells[2] = 7
    middle := m.cells[1:3]
    middle[0] += 1
    return length_of(m.cells) * 1000 + length_of(middle) * 100 + m.cells[1] * 10 + m.cells[2]

main :: proc() Int ->
    wrong := 0
    wrong += check("a struct of nothing has zero elements: %lld", default_is_zero(), 0)
    wrong += check("elements of a field are assigned, 5 + 7 + 100: %lld", element_assignment(), 112)
    wrong += check("an array literal gives a field its elements: %lld", literal_fields(), 1439)
    wrong += check("a copy has elements of its own, 11 and 22: %lld", copy_is_independent(), 1122)
    wrong += check("a struct is passed with its array, 1 + 2 + 3 + 4: %lld", pass_to_procedure(), 10)
    wrong += check("a pointer reaches the elements, 2 + 40: %lld", through_pointer(), 42)
    wrong += check("the length of a field and of its slice: %lld", length_and_slice(), 4277)
    return wrong
