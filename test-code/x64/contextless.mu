// A procedure that is marked `#(contextless)` has no hidden context, so it is what C expects: C can
// call it back, and a pointer to one can point to a function of C. The output is plain ASCII, and
// the exit code of the program is the number of checks that failed, so 0 means that all of them
// passed.

package contextless_use

import foreign libc

foreign libc ->
    puts :: proc(content: C_Str) Int -> ...
    abs :: proc(value: C_Int) C_Int -> ...
    qsort :: proc(values: ^C_Int, count: Int, size: Int, compare: ^proc #(contextless) (^C_Int, ^C_Int) C_Int) -> ...

/// Prints `label` and gives 0 when `holds`, and 1 when it does not, with a line that says so.
check :: proc(label: C_Str, holds: Bool) Int ->
    puts(label)
    if holds ->
        return 0
    puts(str_to_c_str("    FAILED"))
    return 1

add :: proc #(contextless) (first: Int, second: Int) Int ->
    return first + second

/// A contextless procedure can call others of its kind, foreign ones and built-in ones, directly
/// and through a pointer.
add_three :: proc #(contextless) (first: Int, second: Int, third: Int) Int ->
    f := add
    return add(f(first, second), third)

/// C calls this to compare two elements of the array that `qsort` sorts.
ascending :: proc #(contextless) (first: ^C_Int, second: ^C_Int) C_Int ->
    return first^ - second^

c_int :: proc(number: Int) C_Int ->
    return cast(C_Int)int_to_i32(number)

/// A pointer that is a parameter, in a procedure that has a context.
apply :: proc(f: ^proc #(contextless) (Int, Int) Int) Int ->
    return f(20, 22)

main :: proc() Int ->
    failures := 0
    failures += check(str_to_c_str("a contextless procedure is called"), add_three(1, 2, 3) == 6)
    failures += check(str_to_c_str("and through a parameter"), apply(add) == 42)

    pointer: ^proc #(contextless) (Int, Int) Int = nil
    failures += check(str_to_c_str("a pointer can be nil"), pointer == nil)
    pointer = add
    failures += check(str_to_c_str("and is called through"), pointer(2, 3) == 5)

    absolute: ^proc #(contextless) (C_Int) C_Int = abs
    failures += check(str_to_c_str("a pointer to a function of C"), cast(Int)absolute(c_int(-7)) == 7)
    show := puts
    show(str_to_c_str("puts called through a pointer"))

    unsorted := [5]C_Int { c_int(4), c_int(-2), c_int(9), c_int(0), c_int(3) }
    qsort(@unsorted[0], length_of(unsorted), 4, ascending)
    failures += check(str_to_c_str("C calls a procedure of the program"), cast(Int)unsorted[0] == -2 and cast(Int)unsorted[4] == 9)
    return failures
