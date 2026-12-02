/// Rectangles and their areas. The package has two files, `shapes.mu` and `kinds.mu`, which use
/// each other's definitions without importing anything.
package shapes

/// The name of a field outside the program, which any package can attach.
label :: attr(name: Str)

Rectangle :: struct ->
    width #(label("w")): Int
    height: Int
    kind: Kind

/// The rectangles that `create` has made.
made_count #(static) := 0

create :: proc(width: Int, height: Int) Rectangle ->
    made_count += 1
    return Rectangle { width = width, height = height, kind = kind_of(width, height) }

area :: proc(rectangle: Rectangle) Int ->
    return rectangle.width * rectangle.height

/// A procedure that is polymorphic: a caller in any package gives it types of its own.
first_of :: proc(values: []$T) T ->
    return values[0]
