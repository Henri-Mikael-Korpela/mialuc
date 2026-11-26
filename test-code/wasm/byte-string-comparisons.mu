package byte_string_comparisons

/// An array, a dynamic array and an array slice of `Byte` are compared with `==` and `not=` to a
/// string that is known when the program is compiled and is ASCII, which has one byte for each
/// character. So several characters are looked for in bytes at once, such as a keyword.

KEYWORD :: "if"

/// The bytes of `if c`, a carriage return and a new line.
is_if_at :: proc(start: Int) Bool ->
    bytes := [const]Byte { 105, 102, 32, 99, 13, 10 }
    return bytes[start:start + 2] == "if"

/// The string can come first, and a constant is a string too.
is_not_keyword_at :: proc(start: Int) Bool ->
    bytes := [const]Byte { 105, 102, 32, 99, 13, 10 }
    return KEYWORD not= bytes[start:start + 2]

/// A slice of another length than the string is not the same as it.
is_if_between :: proc(start: Int, end: Int) Bool ->
    bytes := [const]Byte { 105, 102, 32, 99, 13, 10 }
    return bytes[start:end] == "if"

is_empty_between :: proc(start: Int, end: Int) Bool ->
    bytes := [const]Byte { 105, 102, 32, 99, 13, 10 }
    return bytes[start:end] == ""

is_line_end :: proc(bytes: []Byte) Bool ->
    return bytes == "\r\n"

ends_with_line_end :: proc() Bool ->
    bytes := [const]Byte { 105, 102, 32, 99, 13, 10 }
    return is_line_end(bytes[4:6])

/// An array has as many elements as the string has bytes.
is_array_changed :: proc() Bool ->
    word := [2]Byte { 105, 102 }
    was_if := word == "if"
    word[0] = 111
    return was_if and "of" == word and word not= "if"

/// A dynamic array, whose length changes.
count_dynamic_matches :: proc() Int ->
    growing := [dynamic]Byte
    count := 0
    if growing == "" ->
        count += 1
    first : Byte = 105
    second : Byte = 102
    append(%growing, first)
    if growing == "if" ->
        count += 100
    append(%growing, second)
    if growing == "if" ->
        count += 1
    if growing[1:2] == "f" ->
        count += 1
    return count
