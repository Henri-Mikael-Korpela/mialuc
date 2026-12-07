// A procedure that is marked `#(contextless)` has no hidden context: JavaScript calls what the
// module exports under its name with no function in between, and a pointer to one can point to a
// function of JavaScript.

package contextless_use

import foreign js "functions"

foreign js ->
    double :: proc(value: Int) Int -> ...

add :: proc #(contextless) (first: Int, second: Int) Int ->
    return first + second

/// A contextless procedure calls others of its kind, directly and through a pointer.
add_three :: proc #(contextless) (first: Int, second: Int, third: Int) Int ->
    f := add
    return add(f(first, second), third)

apply :: proc(f: ^proc #(contextless) (Int) Int, value: Int) Int ->
    return f(value)

/// A pointer to a function of JavaScript, which is imported.
twice_through_pointer :: proc(value: Int) Int ->
    pointer: ^proc #(contextless) (Int) Int = nil
    pointer = double
    return apply(pointer, value)
