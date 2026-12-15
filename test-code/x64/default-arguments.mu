// A parameter can have a default value, written after its type as in `step: Int = 10`, and a call
// can give an argument by the name of its parameter, as in `weigh(1, bonus = 5)`. The arguments
// without a name are for the first parameters, the ones with a name come after them, and a
// parameter that no argument is for takes its default value, which is a literal. The arguments are
// evaluated in the order of the parameters. The exit code of the program is the number of wrong
// results, 0.

package default_arguments

import foreign libc

foreign libc ->
    printf :: proc(format: C_Str, number: Int) Int -> ...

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

/// The counter is advanced by each call that is an argument, which shows the order of evaluation.
next :: proc(counter: ^Int) Int ->
    counter^ += 1
    return counter^

square_area :: proc(side: Int, unit: Int = 1) Int ->
    return side * side * unit

rectangle_area :: proc(width: Int, height: Int, unit: Int = 1) Int ->
    return width * height * unit

area :: proc { square_area, rectangle_area }

/// A polymorphic procedure takes defaults too, and the type parameter is deduced from the other
/// arguments, so the literal 0 is an `Int` for a slice of them.
sum_from :: proc(values: []$T, start: T = 0) T ->
    total := start
    for value in values ->
        total += value
    return total

check :: proc(format: C_Str, got: Int, expected: Int) Int ->
    printf(format, got)
    if got == expected ->
        return 0
    return 1

main :: proc() Int ->
    failures := 0
    failures += check("only the first argument, 1 + 20 + 300 = 321: %lld\n", weigh(1), 321)
    failures += check("a name for the last, 1 + 20 + 15 = 36: %lld\n", weigh(1, bonus = 5), 36)
    failures += check("a name for the middle, 1 + 6 + 300 = 307: %lld\n", weigh(1, step = 3), 307)
    failures += check("names in another order, 1 + 4 + 15 = 20: %lld\n", weigh(1, bonus = 5, step = 2), 20)
    failures += check("a name for the first, 1 + 20 + 300 = 321: %lld\n", weigh(base = 1), 321)
    failures += check("all by position, 1 + 4 + 9 = 14: %lld\n", weigh(1, 2, 3), 14)
    failures += check("all by name, 14: %lld\n", weigh(bonus = 3, base = 1, step = 2), 14)
    failures += check("calls as arguments, 321 + 20 + 960 = 1301: %lld\n", weigh(weigh(1), bonus = weigh(0)), 1301)

    counter := 0
    failures += check("evaluated in the order of the parameters, 1 + 2 + 6 = 9: %lld\n", weigh(1, bonus = next(@counter), step = next(@counter)), 9)

    failures += check("float, string and byte defaults, 50 + 500 + 70000 = 70550: %lld\n", describe(10.0), 70550)
    failures += check("a bool and an enum member by name, 70550 + 3000000: %lld\n", describe(10.0, shade = .DARK, flip = true), 3070550)
    failures += check("a string by name, 50 + 100 + 70000 = 70150: %lld\n", describe(10.0, label = "x"), 70150)
    failures += check("a float by position, 40 + 500 + 70000 = 70540: %lld\n", describe(10.0, 0.4), 70540)

    failures += check("a group, a name picks the square, 3 * 3 * 2 = 18: %lld\n", area(3, unit = 2), 18)
    failures += check("a group, a name picks the rectangle, 3 * 4 = 12: %lld\n", area(3, height = 4), 12)
    failures += check("a group, a default is taken, 3 * 3 = 9: %lld\n", area(3), 9)

    numbers := [3]Int { 1, 2, 3 }
    failures += check("a polymorphic procedure, 6: %lld\n", sum_from(numbers[:]), 6)
    failures += check("a polymorphic procedure with a name, 5 + 6 = 11: %lld\n", sum_from(numbers[:], start = 5), 11)

    // A pointer to a procedure takes all the arguments, and the defaults are not part of its type.
    through : ^proc(Int, Int, Int) Int = weigh
    failures += check("a pointer to a procedure, 1 + 4 + 9 = 14: %lld\n", through(1, 2, 3), 14)
    return failures
