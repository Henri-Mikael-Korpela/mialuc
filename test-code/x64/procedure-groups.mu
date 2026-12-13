// Procedure groups: one name for several procedures, of which a call picks one by its
// arguments.

package procedure_groups

import foreign libc

foreign libc ->
    puts :: proc(content: C_Str) Int -> ...

Color :: enum Int ->
    RED
    GREEN

bool_to_text :: proc(b: Bool) Str ->
    return "bool"

int_to_text :: proc(i: Int) Str ->
    return "int"

text_to_text :: proc(text: Str) Str ->
    return "text"

any_to_text :: proc(value: $T) Str ->
    return "any"

slice_to_text :: proc(values: []$T) Str ->
    return "slice"

color_to_text :: proc(color: Color) Str ->
    return "color"

pointer_to_text :: proc(number: ^Int) Str ->
    return "pointer"

two_to_text :: proc(number: Int, text: Str) Str ->
    return "two"

to_text :: proc {
    bool_to_text,
    int_to_text,
    text_to_text,
    any_to_text,
    slice_to_text,
    color_to_text,
    two_to_text,
}

point_text :: proc { pointer_to_text }

small_to_text :: proc(number: Byte) Str ->
    return "byte"

wide_to_text :: proc(number: I64) Str ->
    return "i64"

sized :: proc { small_to_text, wide_to_text }

min_f :: proc(a: F64, b: F64) F64 ->
    if a < b ->
        return a
    return b

min_i :: proc(a: Int, b: Int) Int ->
    if a < b ->
        return a
    return b

min :: proc { min_f, min_i }

pair :: proc(number: Int) (Int, Int) ->
    return number, number + 1

length_and_two :: proc(text: Str) (Int, Int) ->
    return length_of(text), 2

both :: proc { pair, length_and_two }

forty :: proc #(contextless) (number: Int) Int ->
    return 40

with_context :: proc(text: Str) Int ->
    return 1

either :: proc { forty, with_context }

without_context :: proc #(contextless) () Int ->
    return either(1)

wrapped :: proc(value: $T) Str ->
    return to_text(value)

check :: proc(name: C_Str, is_ok: Bool) Int ->
    puts(name)
    if is_ok ->
        return 0
    puts("  wrong")
    return 1

main :: proc() Int ->
    failures := 0
    number := 5
    ratio := 3.0
    values: [3]Int = [3]Int { 1, 2, 3 }
    color := Color.GREEN
    octet : Byte = 200
    first, second := both(1)
    third, fourth := both("abc")

    failures += check("to_text(true)", to_text(true) == "bool")
    failures += check("to_text(123)", to_text(123) == "int")
    failures += check("to_text('s')", to_text("s") == "text")
    failures += check("to_text(number)", to_text(number) == "int")
    failures += check("to_text(ratio)", to_text(ratio) == "any")
    failures += check("to_text(values)", to_text(values) == "slice")
    failures += check("to_text(color)", to_text(color) == "color")
    failures += check("to_text(.RED)", to_text(.RED) == "color")
    failures += check("to_text(1, 'x')", to_text(1, "x") == "two")
    failures += check("to_text(min(number, 2))", to_text(min(number, 2)) == "int")
    failures += check("to_text(min(ratio, 1.0))", to_text(min(ratio, 1.0)) == "any")
    failures += check("wrapped(number)", wrapped(number) == "int")
    failures += check("wrapped(ratio)", wrapped(ratio) == "any")
    failures += check("wrapped('s')", wrapped("s") == "text")
    failures += check("point_text(nil)", point_text(nil) == "pointer")
    failures += check("point_text(@number)", point_text(@number) == "pointer")
    failures += check("sized(octet)", sized(octet) == "byte")
    failures += check("sized(1000)", sized(1000) == "i64")
    failures += check("min(ratio, 2.5) == 2.5", min(ratio, 2.5) == 2.5)
    failures += check("min(number, 2) == 2", min(number, 2) == 2)
    failures += check("min(1, 2) == 1", min(1, 2) == 1)
    failures += check("min(min(number, 9), min(7, number)) == 5", min(min(number, 9), min(7, number)) == 5)
    failures += check("first == 1 and second == 2 and third == 3 and fourth == 2", first == 1 and second == 2 and third == 3 and fourth == 2)
    failures += check("without_context() + either('y') + either(2) == 81", without_context() + either("y") + either(2) == 81)

    return failures
