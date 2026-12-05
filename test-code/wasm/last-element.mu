// The built-in procedure `last_element_of`, which gives the last element of a compile-time array, an
// array slice or a dynamic array, as `a[length_of(a) - 1]` does, but is given the sequence once.
// A sequence with no elements has no last one, so the program traps.

package last_element

Point :: struct ->
    x: Int
    y: Int

Color :: enum Int ->
    RED
    GREEN
    BLUE

/// The last element of a compile-time array.
of_array :: proc() Int ->
    numbers := [const]Int { 3, 6, 9 }
    return last_element_of(numbers)

/// Of an array slice, which is the last element of what it views and not of the whole array, and of a
/// slice that a range makes where it is given.
of_slice :: proc() Int ->
    numbers := [const]Int { 1, 2, 3, 4, 5 }
    start := numbers[:3]
    return last_element_of(start) * 100 + last_element_of(numbers[1:4]) * 10 + last_element_of(numbers[4:])

/// Of a dynamic array, which is another element after each `append`.
of_dynamic_array :: proc() Int ->
    numbers := [dynamic]Int
    append(%numbers, 4)
    first := last_element_of(numbers)
    append(%numbers, 5, 6)
    return first * 10 + last_element_of(numbers)

/// Of elements that `make` made.
of_made_elements :: proc() Int ->
    numbers := make([]Int, 3)
    defer destroy(numbers)
    numbers[2] = 42
    return last_element_of(numbers)

/// Elements that take 1, 4 and 8 bytes of an array: a `Byte`, a `C_Int` and an `F64`.
of_numbers_of_other_sizes :: proc() Int ->
    bytes := [3]Byte { 10, 20, 30 }
    c_numbers := [3]C_Int { 1, 2, -7 }
    floats := [const]F64 { 0.5, 2.5 }
    return cast(Int)last_element_of(bytes) * 1000 + cast(Int)last_element_of(c_numbers) * 10 + cast(Int)last_element_of(floats)

/// A `Bool`, an enum and a pointer.
of_other_elements :: proc() Int ->
    flags := [const]Bool { false, true }
    colors := [const]Color { .RED, .BLUE }
    number := 8
    pointers := [const]^Int { %number }
    total := 0
    if last_element_of(flags) ->
        total += 1
    if last_element_of(colors) == .BLUE ->
        total += 10
    pointer := last_element_of(pointers)
    return total + pointer^ * 100

/// A `Str` and a struct, which are more than one word. The struct is a copy of the element.
of_strings_and_structs :: proc() Int ->
    names := [const]Str { "Ada", "Grace" }
    points := [const]Point { Point { x = 1, y = 2 }, Point { x = 3, y = 4 } }
    name := last_element_of(names)
    point := last_element_of(points)
    point.x = 9
    return length_of(name) * 1000 + length_of(last_element_of(names)) * 100 + points[1].x * 10 + point.x

/// Gives `values`, and counts that it was called.
counted :: proc(values: []Int, calls: ^Int) []Int ->
    calls^ += 1
    return values

/// What is given to `last_element_of` is worked out once.
argument_evaluated_once :: proc() Int ->
    numbers := [const]Int { 1, 2, 3 }
    calls := 0
    last := last_element_of(counted(numbers, %calls))
    return last * 10 + calls

/// The type of the element is known, so it gives a type parameter its type.
twice :: proc(value: $T) T ->
    return value + value

as_argument :: proc() Int ->
    numbers := [const]Int { 5, 21 }
    return twice(last_element_of(numbers))

of_nothing :: proc(count: Int) Int ->
    numbers := [const]Int { 1, 2, 3 }
    return last_element_of(numbers[:count])
