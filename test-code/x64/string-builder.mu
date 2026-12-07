// The procedures of `mu:strings` that add to a `Str_Builder`. The exit code of the program is the
// number of wrong results, 0.

package string_builder

import "mu:strings"

import foreign libc

foreign libc ->
    puts :: proc(content: C_Str) Int -> ...

/// Prints the name of the check, and counts it as wrong when the builder does not have the text.
/// The builder is emptied for the next check.
check :: proc(name: C_Str, builder: ^mu.Str_Builder, expected: Str) Int ->
    is_expected := mu.str_builder_to_str(builder) == expected
    destroy(builder.data[:])
    puts(name)
    if is_expected ->
        return 0
    puts(" (wrong)")
    return 1

main :: proc() Int ->
    wrong := 0

    zero := mu.str_builder_make(context.allocator)
    mu.str_builder_append_int(@zero, 0)
    wrong += check("zero", @zero, "0")

    numbers := mu.str_builder_make(context.allocator)
    mu.str_builder_append_int(@numbers, 1234567890)
    mu.str_builder_append_int(@numbers, -42)
    wrong += check("a positive and a negative number", @numbers, "1234567890-42")

    largest := mu.str_builder_make(context.allocator)
    mu.str_builder_append_int(@largest, 9223372036854775807)
    wrong += check("the largest number", @largest, "9223372036854775807")

    smallest := mu.str_builder_make(context.allocator)
    mu.str_builder_append_int(@smallest, -9223372036854775807 - 1)
    wrong += check("the smallest number", @smallest, "-9223372036854775808")

    bytes := [3]Byte { 'a', 'b', 'c' }
    appended := mu.str_builder_make(context.allocator)
    mu.str_builder_append_bytes(@appended, bytes)
    mu.str_builder_append_bytes(@appended, bytes[1:1])
    mu.str_builder_append_bytes(@appended, bytes[1:])
    wrong += check("bytes", @appended, "abcbc")

    not_text := [1]Byte { 255 }
    invalid := mu.str_builder_make(context.allocator)
    mu.str_builder_append_bytes(@invalid, not_text)
    wrong += check("bytes that are not UTF-8 give an empty text", @invalid, "")

    single := mu.str_builder_make(context.allocator)
    mu.str_builder_append_byte(@single, '\r')
    mu.str_builder_append_byte(@single, '\n')
    wrong += check("single bytes", @single, "\r\n")

    return wrong
