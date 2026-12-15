package default_arguments

Shade :: enum Int ->
    LIGHT
    DARK

weigh :: proc(base: Int, step: Int = 10, bonus: Int = 100) Int ->
    return base + step * 2 + bonus * 3

/// Defaults of several kinds: a float, a bool, an enum member, a string and a byte.
describe :: proc(amount: F64, scale: F64 = 0.5, flip: Bool = false, shade: Shade = .LIGHT, label: Str = "plain", tag: Byte = 7) Int ->
    total := cast(Int)(amount * scale * 10.0) + length_of(label) * 100 + cast(Int)tag * 10000
    if flip ->
        total += 1000000
    if shade == .DARK ->
        total += 2000000
    return total

next :: proc(counter: ^Int) Int ->
    counter^ += 1
    return counter^

square_area :: proc(side: Int, unit: Int = 1) Int ->
    return side * side * unit

rectangle_area :: proc(width: Int, height: Int, unit: Int = 1) Int ->
    return width * height * unit

area :: proc { square_area, rectangle_area }

sum_from :: proc(values: []$T, start: T = 0) T ->
    total := start
    for value in values ->
        total += value
    return total

only_first :: proc() Int ->
    return weigh(1)

by_name :: proc() Int ->
    return weigh(1, bonus = 5)

other_order :: proc() Int ->
    return weigh(1, bonus = 5, step = 2)

nested :: proc() Int ->
    return weigh(weigh(1), bonus = weigh(0))

in_order_of_parameters :: proc() Int ->
    counter := 0
    return weigh(1, bonus = next(@counter), step = next(@counter))

kinds_of_default :: proc() Int ->
    return describe(10.0)

kinds_by_name :: proc() Int ->
    return describe(10.0, shade = .DARK, flip = true)

string_by_name :: proc() Int ->
    return describe(10.0, label = "x")

group_square :: proc() Int ->
    return area(3, unit = 2)

group_rectangle :: proc() Int ->
    return area(3, height = 4)

group_default :: proc() Int ->
    return area(3)

polymorphic :: proc() Int ->
    numbers := [3]Int { 1, 2, 3 }
    return sum_from(numbers[:]) + sum_from(numbers[:], start = 5) * 100

through_pointer :: proc() Int ->
    through : ^proc(Int, Int, Int) Int = weigh
    return through(1, 2, 3)
