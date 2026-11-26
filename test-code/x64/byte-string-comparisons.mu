// An array, a dynamic array and an array slice of `Byte` compared with a string with `==` and
// `not=`: the string is known when the program is compiled and its characters are in the ASCII
// range, from 0 to 127, each of which is one byte in UTF-8, so the two are the same when they have
// the same bytes. That is the way to look for several characters in bytes that are read, such as a
// keyword or the end of a line. The exit code of the program is the number of wrong results, 0.

package byte_string_comparisons

import foreign libc

foreign libc ->
    printf :: proc(format: C_Str, number: Int) Int -> ...
    puts :: proc(content: C_Str) Int -> ...

KEYWORD :: "if"
TYPED : Str : "if c"
JOINED :: "i" ++ 'f'

/// Prints a line with the number, and counts it as wrong when it is not what was expected.
check :: proc(format: C_Str, number: Int, expected: Int) Int ->
    printf(format, number)
    if number == expected ->
        puts("")
        return 0
    puts(" (wrong)")
    return 1

flag :: proc(is_true: Bool) Int ->
    if is_true ->
        return 1
    return 0

is_line_end :: proc(bytes: []Byte) Bool ->
    return bytes == "\r\n"

/// A polymorphic procedure whose elements are bytes when it is compared with a string.
starts_with_if :: proc(elements: []$T) Bool ->
    return length_of(elements) >= 2 and elements[0:2] == "if"

main :: proc() Int ->
    wrong := 0

    // The bytes of `if c`, a carriage return, a new line, a zero and the delete.
    bytes := [const]Byte { 105, 102, 32, 99, 13, 10, 0, 127 }
    all := bytes[:]

    // A slice, with the string on either side.
    wrong += check("the first two are if: %lld", flag(all[0:2] == "if"), 1)
    wrong += check("the string first: %lld", flag("if" == all[0:2]), 1)
    wrong += check("not= if is %lld", flag(all[0:2] not= "if"), 0)
    wrong += check("the string first, not= is %lld", flag("of" not= all[0:2]), 1)
    wrong += check("the first two are not of: %lld", flag(all[0:2] == "of"), 0)
    wrong += check("the last differs: %lld", flag(all[0:2] == "ix"), 0)
    wrong += check("the case differs: %lld", flag(all[0:2] == "If"), 0)
    wrong += check("the next two are: %lld", flag(all[2:4] == " c"), 1)

    // Slices of another length than the string are not the same as it.
    wrong += check("a shorter slice is not it: %lld", flag(all[0:1] == "if"), 0)
    wrong += check("a longer slice is not it: %lld", flag(all[0:3] == "if"), 0)
    wrong += check("a longer slice not= it: %lld", flag(all[0:3] not= "if"), 1)
    wrong += check("an empty slice is empty: %lld", flag(all[2:2] == ""), 1)
    wrong += check("a slice that has bytes is not empty: %lld", flag(all[0:2] == ""), 0)

    // Escape sequences, the zero and the last character of the range.
    wrong += check("the line end is found: %lld", flag(is_line_end(all[4:6])), 1)
    wrong += check("other bytes are not one: %lld", flag(is_line_end(all[3:5])), 0)
    wrong += check("the zero is compared: %lld", flag(all[5:8] == "\n\000\x7F"), 1)
    wrong += check("the byte after a zero too: %lld", flag(all[5:8] == "\n\000x"), 0)

    // Constants: a literal that is named, a typed one and joined ones.
    wrong += check("a constant is %lld", flag(all[0:2] == KEYWORD), 1)
    wrong += check("a typed constant is %lld", flag(all[0:4] == TYPED), 1)
    wrong += check("a joined constant is %lld", flag(all[0:2] == JOINED), 1)
    wrong += check("a joined literal is %lld", flag(all[0:4] == "if" ++ " c"), 1)

    // An array, which has as many elements as the string has bytes, and a compile-time array.
    word := [2]Byte { 105, 102 }
    wrong += check("an array is %lld", flag(word == "if"), 1)
    wrong += check("an array, the string first: %lld", flag("if" == word), 1)
    wrong += check("an array not= another string: %lld", flag(word not= "of"), 1)
    word[0] = 111
    wrong += check("an array that was changed: %lld", flag(word == "of"), 1)
    fixed := [const]Byte { 111, 107 }
    wrong += check("a compile-time array is %lld", flag(fixed == "ok"), 1)

    // A dynamic array, whose length changes.
    growing := [dynamic]Byte
    wrong += check("an empty dynamic array is empty: %lld", flag(growing == ""), 1)
    append(%growing, 105)
    wrong += check("one byte is not if: %lld", flag(growing == "if"), 0)
    append(%growing, 102)
    wrong += check("a dynamic array is %lld", flag(growing == "if"), 1)
    wrong += check("a slice of it is %lld", flag(growing[1:2] == "f"), 1)

    // A byte above 127 is not a character of a string.
    high := [const]Byte { 195, 169 }
    wrong += check("high bytes are not letters: %lld", flag(high == "ab"), 0)

    // A condition, and a polymorphic procedure.
    if all[0:2] == "if" and all[2:3] == " " ->
        wrong += check("condition is %lld", 1, 1)
    else ->
        wrong += check("condition is %lld", 0, 1)
    wrong += check("a polymorphic procedure is %lld", flag(starts_with_if(all)), 1)

    // A part of a string, which counts characters, is a string, and is compared as one.
    text := "if condition"
    wrong += check("the start of a string is %lld", flag(text[0:2] == "if"), 1)
    return wrong
