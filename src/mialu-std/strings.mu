/// Strings: making a `Str` of bytes. They work on every target, as they only use the language itself.
package mu

import "mu:encoding"

Str_Builder :: struct ->
    data: [dynamic]Byte

/// Adds the decimal text of `number` to the end of the bytes of `builder`, with a minus sign before
/// the digits of a negative number.
str_builder_append_int :: proc(builder: ^Str_Builder, number: Int) ->
    // The digits are found from the last one to the first. The smallest `Int` has no positive
    // counterpart, so the number is not negated as a whole, only each digit of it.
    digits := [20]Byte { .. = 0 }
    count := 0
    rest := number
    for ->
        digit := rest mod 10
        if digit < 0 ->
            digit = 0 - digit
        // A digit is from 48 to 57, so it is always a `Byte`.
        character, _ := try_int_to_byte(48 + digit)
        digits[count] = character
        count += 1
        rest /= 10
        if rest == 0 ->
            break
    if number < 0 ->
        append(@builder.data, '-')
    for index in 0..<count ->
        append(@builder.data, digits[count - 1 - index])

/// Adds the UTF-8 of `value` to the end of the bytes of `builder`.
str_builder_append_rune :: proc(builder: ^Str_Builder, value: Rune) ->
    // Casting to 4 bytes gives the UTF-8 of the character, of which only the first `count` are used.
    encoded := cast([4]Byte)value
    for index in 0..<mu.utf8_length(value) ->
        append(@builder.data, encoded[index])

/// Adds the UTF-8 of `text` to the end of the bytes of `builder`. MISSING: reading the bytes of a
/// `Str`, which would make this a copy of them at once.
str_builder_append_str :: proc(builder: ^Str_Builder, text: Str) ->
    for character in text ->
        str_builder_append_rune(builder, character)

str_builder_make :: proc() Str_Builder ->
    return Str_Builder{}

/// The `Str` of the bytes of `builder`, which views them without a copy, so it is only good until
/// the next append, as that can move the bytes.
str_builder_to_str :: proc(builder: ^Str_Builder) Str ->
    text, is_valid := mu.utf8_decode(builder.data[:])
    // Only whole UTF-8 characters are ever appended, so the bytes are always valid.
    if not is_valid ->
        return ""
    return text

/// Makes a `Str` of `bytes`, which is a text of the ASCII range only, and says whether it could: the
/// second value is `false`, and the `Str` is empty, when a byte is 128 or more, which is not a
/// character of the ASCII range.
try_bytes_to_str_ascii :: proc(bytes: []Byte) (Str, Bool) ->
    for value in bytes ->
        if value > 127 ->
            return "", false
    // Every character of the ASCII range is one byte of UTF-8, so these bytes are valid.
    text, is_valid := mu.utf8_decode(bytes)
    return text, is_valid
