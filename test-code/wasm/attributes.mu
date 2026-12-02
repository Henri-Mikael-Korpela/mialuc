// Attributes are metadata about the fields of a struct. They are defined with `attr` and attached
// with `#( )` after the name of a field, as in `name #(key("full_name")): Str`. The compiler checks that
// the attribute is defined and that its arguments are constants of the types of its parameters, and
// adds nothing to the module: the fields have the same values as without attributes.

package attributes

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

node_new :: proc(number: Int) Node ->
    return Node {
        first = 1,
        second = "two",
        third = 3,
        inner = { deep = 4 },
        kind = .NUMBER,
        number = number,
    }

/// The sum of the numbers of a node whose number is 5.
node_sum :: proc() Int ->
    node := node_new(5)
    sum := node.first + node.third + node.inner.deep
    if node.kind == .NUMBER ->
        sum += node.number
    return sum

second_text :: proc() Str ->
    node := node_new(0)
    return node.second

boxed :: proc(number: Int) Int ->
    box := Box(Int) { value = number }
    return box.value
