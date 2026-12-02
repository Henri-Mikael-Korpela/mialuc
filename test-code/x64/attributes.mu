// Attributes are metadata about the fields of a struct. They are defined with `attr` and attached
// with `#( )` after the name of a field. They add nothing to the program that is built, so the fields
// have the same values and sizes as without them. The exit code is the number of wrong results, 0.

package attributes

import foreign libc

foreign libc ->
    printf :: proc(format: C_Str, number: Int) Int -> ...

/// The field is not written out.
hidden :: attr()

/// The name that the field has outside the program.
key :: attr(name: Str)

/// What a number can be, with a value of each kind that a parameter can have.
limits :: attr(low: Int, high: Int, scale: F32, required: Bool, unit: Rune, tag: Byte)

LOW :: 1
PREFIX :: "user_"

Kind :: enum Int ->
    NUMBER
    TEXT

Node :: struct ->
    /// An attribute that has no parameters is written with or without parentheses.
    first #(hidden): Int
    second #(hidden())(key(PREFIX ++ "second")): Str
    third #(limits(LOW, LOW + 2, 1.5, not false, 'm', 'x')): Int
    inner #(key(int_to_str(LOW))): struct ->
        deep #(hidden): Int
    kind #(key("kind")): Kind
    union match kind ->
        case .NUMBER ->
            number #(key("number")): Int
        case .TEXT ->
            text #(hidden): Str

Box :: struct($T: type_id) ->
    value #(key("value")): T

check :: proc(actual: Int, expected: Int) Int ->
    if actual == expected ->
        return 0
    printf("expected another number than %lld\n", actual)
    return 1

main :: proc() Int ->
    node := Node {
        first = 1,
        second = "two",
        third = 3,
        inner = { deep = 4 },
        kind = .NUMBER,
        number = 5,
    }
    box := Box(Int) { value = 6 }
    wrong := 0
    wrong += check(node.first + node.third + node.inner.deep, 8)
    wrong += check(length_of(node.second), 3)
    if node.kind == .NUMBER ->
        wrong += check(node.number, 5)
    wrong += check(box.value, 6)
    printf("%lld wrong results\n", wrong)
    return wrong
