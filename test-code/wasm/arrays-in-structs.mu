package arrays_in_structs

Color :: struct ->
    r: Int
    g: Int

/// An array of a written length is a field like any other: its elements are in the struct, so a
/// copy of the struct has elements of its own.
Matrix :: struct ->
    tag: Byte
    cells: [4]Int
    colors: [2]Color
    last: Int

Place :: struct ->
    name: Str
    inner: Matrix

/// The default value of a struct has zero in every element.
default_is_zero :: proc() Int ->
    m := Matrix {}
    return m.cells[0] + m.cells[3] + m.colors[1].g + m.last

element_assignment :: proc() Int ->
    m := Matrix {}
    m.cells[2] = 5
    m.cells[3] += 7
    m.colors[1].g = 100
    return m.cells[2] + m.cells[3] + m.colors[1].g

/// An array literal gives the elements of a field, and they are copied into the struct.
literal_fields :: proc() Int ->
    m := Matrix { tag = 1, cells = [4]Int { 1, 2, 3, 4 }, colors = [2]Color { Color { r = 1, g = 2 }, Color { r = 3, g = 4 } }, last = 9 }
    return m.cells[0] * 1000 + m.cells[3] * 100 + m.colors[1].r * 10 + m.last

/// A copy of a struct has copies of its arrays, so changing one leaves the other as it was.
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

/// A struct with an array is passed as an argument, and the procedure reads its elements.
pass_to_procedure :: proc() Int ->
    m := Matrix { tag = 0, cells = [4]Int { 1, 2, 3, 4 }, colors = [2]Color { Color {}, Color {} }, last = 0 }
    return sum_cells(m)

set_cell :: proc(m: ^Matrix, index: Int, value: Int) ->
    m.cells[index] = value

/// A pointer to a struct reaches the elements of its arrays, which the procedure changes.
through_pointer :: proc() Int ->
    m := Matrix {}
    set_cell(@m, 3, 40)
    set_cell(@m, 0, 2)
    return m.cells[0] + m.cells[3]

/// The length of the array of a field is part of its type, and a slice views its elements.
length_and_slice :: proc() Int ->
    m := Matrix {}
    m.cells[1] = 6
    m.cells[2] = 7
    middle := m.cells[1:3]
    middle[0] += 1
    return length_of(m.cells) * 1000 + length_of(middle) * 100 + m.cells[1] * 10 + m.cells[2]

/// A struct that has a struct with an array has it in its own bytes, also in an array of them.
nested_and_in_array :: proc() Int ->
    p := Place { name = "here", inner = Matrix {} }
    p.inner.cells[2] = 8
    places := [2]Place { p, p }
    places[1].inner.cells[2] = 9
    return places[0].inner.cells[2] * 10 + places[1].inner.cells[2]

/// An index that is not below the length traps, as it does for any array.
index_out_of_range :: proc(index: Int) Int ->
    m := Matrix {}
    m.cells[index] = 1
    return m.cells[0]
