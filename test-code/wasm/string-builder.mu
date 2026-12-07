// The procedures of `mu:strings` that add to a `Str_Builder`.

package string_builder

import "mu:strings"

/// Whether the builder has the text, which also gives its bytes back.
has_text :: proc(builder: ^mu.Str_Builder, expected: Str) Bool ->
    is_expected := mu.str_builder_to_str(builder) == expected
    destroy(builder.data[:])
    return is_expected

appends_ints :: proc() Bool ->
    builder := mu.str_builder_make(context.allocator)
    mu.str_builder_append_int(@builder, 0)
    mu.str_builder_append_int(@builder, -42)
    mu.str_builder_append_int(@builder, 9223372036854775807)
    mu.str_builder_append_int(@builder, -9223372036854775807 - 1)
    return has_text(@builder, "0-429223372036854775807-9223372036854775808")

appends_bytes :: proc() Bool ->
    bytes := [3]Byte { 'a', 'b', 'c' }
    builder := mu.str_builder_make(context.allocator)
    mu.str_builder_append_bytes(@builder, bytes)
    mu.str_builder_append_bytes(@builder, bytes[1:])
    return has_text(@builder, "abcbc")

appends_single_bytes :: proc() Bool ->
    builder := mu.str_builder_make(context.allocator)
    mu.str_builder_append_byte(@builder, '\r')
    mu.str_builder_append_byte(@builder, '\n')
    return has_text(@builder, "\r\n")
